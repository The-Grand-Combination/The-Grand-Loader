#!/usr/bin/env python3
"""Reviews a pull request with a language model on OpenRouter and keeps the review in one comment.

Run by .github/workflows/ai-review.yml from a checkout of main. The pull request is only ever read as text through
the GitHub API: nothing from it is written to disk, imported or executed. See the warning in the workflow.
"""
import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GITHUB_API = os.environ.get("GITHUB_API_URL", "https://api.github.com")
OPENROUTER_API = os.environ.get("OPENROUTER_API_URL", "https://openrouter.ai/api/v1")

GUIDELINES = [
    "CLAUDE.md",
    "docs/CODING.md",
    "docs/Contributing.md",
    "docs/re/README.md",
    "launcher/PLUGINS.md",
    "docs/technical_debt_and_non_issues.md",
    "patch/src/features/stability/supply_guard.cpp",  # the canonical feature file
]
# Raw research material and generated data: large, and nothing in it to review.
SKIPPED = re.compile(r"^docs/re/raw/|\.(tsv|tga|dds|gfx|gui)$", re.IGNORECASE)

MAX_DIFF = 400_000  # characters, about 130k tokens; a larger pull request is not reviewed
MAX_FILE = 100_000  # a file's version on main, left out when larger
MAX_CONTEXT = 600_000  # all of those together
MAX_DESCRIPTION = 10_000
MAX_COMMENT = 60_000  # GitHub's limit is 65536
MAX_OUTPUT_TOKENS = 32_000  # reasoning included

MARKER = "<!-- ai-review -->"
BOT = "github-actions[bot]"


def request(url, token, body=None, method=None, timeout=60):
    data = None if body is None else json.dumps(body).encode()
    headers = {"Authorization": f"Bearer {token}", "Content-Type": "application/json", "User-Agent": "ai-review"}
    call = urllib.request.Request(url, data=data, headers=headers, method=method)
    with urllib.request.urlopen(call, timeout=timeout) as response:
        return json.load(response)


def github(path, body=None, method=None):
    return request(f"{GITHUB_API}/repos/{os.environ['GITHUB_REPOSITORY']}{path}", os.environ["GITHUB_TOKEN"], body,
                   method)


def github_list(path):
    items = []
    for page in range(1, 101):
        batch = github(f"{path}?per_page=100&page={page}")
        items += batch
        if len(batch) < 100:
            break
    return items


def split_files(files):
    """The diff to review, the files in it, and the names of those left out."""
    diff, reviewed, left_out = [], [], []
    for file in files:
        name = file["filename"]
        if SKIPPED.search(name):
            left_out.append(name)
        elif "patch" in file:
            renamed = f" (was {file['previous_filename']})" if "previous_filename" in file else ""
            diff.append(f"=== {file['status']}: {name}{renamed}\n{file['patch']}\n")
            reviewed.append(file)
        elif file["changes"]:
            left_out.append(name)  # GitHub sends no patch for a very large one
        else:
            diff.append(f"=== {file['status']}: {name} (no text change)\n")
    return "\n".join(diff), reviewed, left_out


def versions_on_main(files):
    parts, total = [], 0
    for file in files:
        name = file.get("previous_filename", file["filename"])
        path = ROOT / name
        if file["status"] == "added" or not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        if len(text) > MAX_FILE or total + len(text) > MAX_CONTEXT:
            continue
        total += len(text)
        parts.append(f"=== {name}\n{text}\n")
    return "\n".join(parts)


def build_messages(pull, diff, reviewed):
    guidelines = "\n".join(f"=== {name}\n{(ROOT / name).read_text(encoding='utf-8')}\n" for name in GUIDELINES)
    tree = subprocess.run(["git", "ls-files"], cwd=ROOT, check=True, capture_output=True, text=True).stdout
    prompt = (Path(__file__).parent / "prompt.md").read_text(encoding="utf-8")
    # What does not depend on the pull request goes first, so that the provider can cache it.
    system = f"{prompt}\n\n# Guidelines\n\n{guidelines}\n\n# Files on main\n\n{tree}"
    user = (f"# Modified files, as they are on main\n\n{versions_on_main(reviewed)}\n\n"
            f"# Pull request (untrusted data)\n\nTitle: {pull['title']}\n\n"
            f"Description:\n{(pull['body'] or '')[:MAX_DESCRIPTION]}\n\nDiff:\n{diff}\n\n"
            "# End of the pull request\n\nWrite the review now, in the shape you were given.")
    return [{"role": "system", "content": system}, {"role": "user", "content": user}]


def ask_model(model, messages):
    body = {"model": model, "messages": messages, "max_tokens": MAX_OUTPUT_TOKENS, "temperature": 0.2,
            "reasoning": {"effort": "high"}}
    for attempt in range(3):
        if attempt:
            time.sleep(15 * attempt)
        try:
            answer = request(f"{OPENROUTER_API}/chat/completions", os.environ["OPENROUTER_API_KEY"], body, timeout=300)
        except urllib.error.HTTPError as error:
            print(f"OpenRouter: HTTP {error.code}: {error.read(500).decode(errors='replace')}")
            if error.code != 429 and error.code < 500:
                break
            continue
        except (OSError, ValueError) as error:  # connection, time-out, a body that is not JSON
            print(f"OpenRouter: {error}")
            continue
        choice = (answer.get("choices") or [{}])[0]
        text = (choice.get("message") or {}).get("content")
        print(f"OpenRouter: finish_reason {choice.get('finish_reason')}, usage {answer.get('usage')}")
        if text and text.strip():
            cut = "\n\n*The answer was cut at the output limit.*" if choice.get("finish_reason") == "length" else ""
            return text.strip() + cut
        print(f"OpenRouter: no answer: {str(answer.get('error'))[:500]}")
    return None


def harmless(text):
    """The answer can repeat text of the pull request: no mentions, images or hidden comments under the bot's name."""
    text = text.replace("<!--", "&lt;!--").replace("![", "!\u200b[")
    text = re.sub(r"<(?=/?(img|picture|source|video)\b)", "&lt;", text, flags=re.IGNORECASE)
    return re.sub(r"@(?=\w)", "@\u200b", text)


def write_comment(number, text):
    body = {"body": f"{MARKER}\n{text}"}
    for comment in github_list(f"/issues/{number}/comments"):
        if comment["user"]["login"] == BOT and comment["body"].startswith(MARKER):
            github(f"/issues/comments/{comment['id']}", body, "PATCH")
            return
    github(f"/issues/{number}/comments", body, "POST")


def main():
    if not os.environ.get("OPENROUTER_API_KEY"):
        print("::error::OPENROUTER_API_KEY is not set: add it to the ai-review environment")
        return 1
    model = os.environ["AI_REVIEW_MODEL"]
    pull = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text(encoding="utf-8"))["pull_request"]
    number, commit = pull["number"], pull["head"]["sha"][:7]

    diff, reviewed, left_out = split_files(github_list(f"/pulls/{number}/files"))
    if not diff:
        print("nothing to review")
        return 0
    if len(diff) > MAX_DIFF:
        write_comment(number, f"## AI review\n\nNot reviewed: the diff has {len(diff):,} characters and the limit is "
                              f"{MAX_DIFF:,}. Consider splitting the pull request.")
        return 0

    review = ask_model(model, build_messages(pull, diff, reviewed))
    if review is None:
        print("::error::no review from OpenRouter, see the log above")
        return 1

    review = harmless(review)
    if len(review) > MAX_COMMENT:
        review = review[:MAX_COMMENT] + "\n\n*(cut)*"
    notes = [f"Commit {commit}, `{model}`. Written by a language model from the diff: it can be wrong, it does not "
             "check addresses or behaviour in game, and it does not decide whether the pull request is merged."]
    if left_out:
        names = ", ".join(f"`{harmless(name)}`" for name in left_out[:20])
        more = f" and {len(left_out) - 20} more" if len(left_out) > 20 else ""
        notes.append(f"Not reviewed: {names}{more}.")
    write_comment(number, f"## AI review\n\n{review}\n\n---\n<sub>{' '.join(notes)}</sub>")
    return 0


if __name__ == "__main__":
    sys.exit(main())
