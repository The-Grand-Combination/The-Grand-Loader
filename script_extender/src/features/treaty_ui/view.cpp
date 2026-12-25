#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "features/treaty_ui/internal.h"
#include "game/objects.h"

// The treaty editor drawn: every function writes the window's elements from the Editor and its treaty.

namespace se::features::treaty_ui {

namespace {

using game::button_text;
using game::edit_text;
using game::enable;
using game::read;
using game::set_edit_text;
using game::set_frame;
using game::set_text;
using game::show;

std::string replace(std::string s, const std::string& token, const std::string& value) {
    for (size_t at = s.find(token); at != std::string::npos; at = s.find(token, at + value.size())) {
        s.replace(at, token.size(), value);
    }
    return s;
}

std::string pounds_of(int64_t fixed) {
    return std::to_string((fixed < 0 ? -fixed : fixed) / kMoneyOne);
}

// The money of the treaty in the editor's direction (Demand: they pay us), in pounds; 0 when it goes the
// other way.
int64_t money_this_way(const Editor& e) {
    int64_t m = treaty::money(e.action); // positive: we pay
    int64_t ours = e.mode == kGive ? m : -m;
    return ours > 0 ? ours / kMoneyOne : 0;
}

// The money edit box: shown while an amount is typed, with the payer's treasury below it. Rewritten only
// when the treaty's money no longer matches what it holds (the money row removed), not while typing.
void refresh_money_edit(Editor& e) {
    bool typing = e.budget >= 0 && e.picked_cb == kMoneyOption;
    show(e.money_edit, typing);
    if (!typing) {
        set_text(e.money_hint, std::string());
        return;
    }
    int64_t pounds = money_this_way(e);
    if (typed_pounds(edit_text(e.money_edit)) != pounds) {
        e.money_typed = pounds ? std::to_string(pounds) : std::string();
        set_edit_text(e.money_edit, e.money_typed);
    }
    int payer = e.mode == kGive ? e.me : e.them;
    int64_t treasury = read<int64_t>(game::country(payer) + game::kCountryTreasury);
    set_text(e.money_hint,
             replace(replace(e.t("SE_TREATY_MONEY_TREASURY"), "$COUNTRY$", country_name(e, payer)), "$MONEY$",
                     pounds_of(treasury)));
}

// A notice: the terms an AI dismantler imposed on us, read only, and OK. No points: they were reckoned
// on the map before the terms moved it.
void refresh_notice(Editor& e) {
    e.dirty = false;
    set_text(e.title, replace(e.t("SE_TREATY_NOTICE_TITLE"), "$COUNTRY$", country_name(e, e.them)));
    set_text(e.terms_label, e.t("SE_TREATY_TERMS"));
    set_text(e.mode_demand_text, std::string());
    set_text(e.mode_give_text, std::string());
    for (uintptr_t b : {e.mode_demand, e.mode_give, e.decline, e.back, e.prev, e.next}) {
        show(b, false);
    }
    for (int i = 0; i < kPickRows; ++i) {
        show(e.picks[i], false);
        show(e.picks_red[i], false);
        cb_icon(e.pick_icons[i], 0);
    }
    set_text(e.pick_label, replace(e.t("SE_TREATY_NOTICE"), "$COUNTRY$", country_name(e, e.them)));
    refresh_money_edit(e);
    set_text(e.score, std::string());
    set_text(e.acceptance, std::string());
    button_text(e.agree, e.t("SE_TREATY_OK"));
    enable(e.agree, true);

    std::vector<treaty::Term> terms = treaty::terms(e.action);
    int pages = std::max(1, static_cast<int>((terms.size() + kTermRows - 1) / kTermRows));
    e.term_page = std::max(0, std::min(e.term_page, pages - 1));
    show(e.term_prev, e.term_page > 0);
    show(e.term_next, e.term_page + 1 < pages);
    set_text(e.term_page_text,
             pages > 1 ? std::to_string(e.term_page + 1) + "/" + std::to_string(pages) : "");
    for (int row = 0; row < kTermRows; ++row) {
        size_t i = static_cast<size_t>(e.term_page * kTermRows + row);
        if (i >= terms.size()) {
            show(e.terms[row], false);
            cb_icon(e.term_icons[row], 0);
            continue;
        }
        const treaty::Term& term = terms[i];
        std::string label = cb_name(e, term.cb);
        if (term.third) {
            label += " " + country_name(e, term.third);
        }
        if (term.province) {
            label += " " + place_name(e, term.cb, term.province);
        }
        show(e.terms[row], true);
        cb_icon(e.term_icons[row], term.cb);
        button_text(e.terms[row],
                    replace(e.t(term.actor == e.me ? "SE_TREATY_TERM_GAIN" : "SE_TREATY_TERM_GIVE"), "$TERM$",
                            label));
    }
}

// Titles, tabs and the buttons at the bottom.
void refresh_header(Editor& e) {
    set_text(e.title, e.budget
                          ? replace(e.t("SE_TREATY_DISMANTLE_TITLE"), "$COUNTRY$", country_name(e, e.them))
                          : e.t("SE_TREATY_TITLE"));
    set_text(e.terms_label, e.t("SE_TREATY_TERMS"));
    set_text(e.mode_demand_text, e.t("SE_TREATY_MODE_DEMAND"));
    set_text(e.mode_give_text, e.budget ? std::string() : e.t("SE_TREATY_MODE_GIVE"));
    if (e.mode_demand && e.mode_give) {
        set_frame(e.mode_demand, e.mode == kDemand ? 2 : 1);
        set_frame(e.mode_give, e.mode == kGive ? 2 : 1);
    }
    show(e.mode_give, !e.budget); // a forced treaty only takes
    show(e.decline, !e.budget);   // and is not cancelled
    button_text(e.back, e.t("SE_TREATY_BACK"));
    button_text(e.agree, e.t(e.budget ? "SE_TREATY_IMPOSE" : "SE_TREATY_SEND"));
    button_text(e.decline, e.t("SE_TREATY_CANCEL"));
}

// The treaty's rows: the money, then its terms, a page at a time.
void refresh_terms(Editor& e) {
    std::vector<treaty::Term> terms = treaty::terms(e.action);
    int64_t m = treaty::money(e.action);
    size_t money_rows = m != 0 ? 1 : 0;
    size_t rows = money_rows + terms.size();
    int term_pages = std::max(1, static_cast<int>((rows + kTermRows - 1) / kTermRows));
    e.term_page = std::max(0, std::min(e.term_page, term_pages - 1));
    show(e.term_prev, e.term_page > 0);
    show(e.term_next, e.term_page + 1 < term_pages);
    set_text(e.term_page_text,
             term_pages > 1 ? std::to_string(e.term_page + 1) + "/" + std::to_string(term_pages) : "");
    for (int row = 0; row < kTermRows; ++row) {
        int i = e.term_page * kTermRows + row;
        if (i >= static_cast<int>(rows)) {
            show(e.terms[row], false);
            cb_icon(e.term_icons[row], 0);
            continue;
        }
        if (static_cast<size_t>(i) < money_rows) {
            std::string label = e.t("SE_TREATY_MONEY") + " " + pounds_of(m);
            show(e.terms[row], true);
            cb_icon(e.term_icons[row], 0);
            button_text(e.terms[row],
                        replace(e.t(m < 0 ? "SE_TREATY_TERM_GAIN" : "SE_TREATY_TERM_GIVE"), "$TERM$", label));
            continue;
        }
        const treaty::Term& term = terms[i - money_rows];
        std::string label = cb_name(e, term.cb);
        if (term.third) {
            label += " " + country_name(e, term.third);
        }
        if (term.province) {
            label += " " + place_name(e, term.cb, term.province);
        }
        char cost[16];
        std::snprintf(cost, sizeof(cost), " (%d)", treaty::term_points(e.action, i - money_rows));
        label = replace(e.t(term.actor == e.me ? "SE_TREATY_TERM_GAIN" : "SE_TREATY_TERM_GIVE"), "$TERM$",
                        label + cost);
        if (e.budget && treaty::costs_infamy_when_forced(term.cb)) {
            label = "\xA7R" + label + "\xA7W"; // red: it costs infamy even here
        }
        show(e.terms[row], true);
        cb_icon(e.term_icons[row], term.cb);
        button_text(e.terms[row], label);
    }
}

// What can be added: CBs, then the picked one's countries or provinces, or the money box.
void refresh_picker(Editor& e) {
    size_t count = option_count(e);
    int pages = static_cast<int>((count + kPickRows - 1) / kPickRows);
    e.page = std::max(0, std::min(e.page, pages - 1));
    std::string pick_label =
        e.picked_cb == kMoneyOption ? e.t("SE_TREATY_PICK_MONEY")
        : choosing_country(e)       ? replace(e.t("SE_TREATY_PICK_COUNTRY"), "$CB$", cb_name(e, e.picked_cb))
        : e.picked_cb               ? replace(e.t("SE_TREATY_PICK_PROVINCE"), "$CB$", cb_name(e, e.picked_cb))
                      : e.t(e.mode == kDemand ? "SE_TREATY_PICK_CB_DEMAND" : "SE_TREATY_PICK_CB_OFFER");
    if (count == 0 && e.picked_cb != kMoneyOption) {
        pick_label = e.t("SE_TREATY_NO_OPTIONS");
    }
    set_text(e.pick_label, pick_label);
    for (int i = 0; i < kPickRows; ++i) {
        size_t index = static_cast<size_t>(e.page * kPickRows + i);
        bool visible = index < count;
        uintptr_t row_cb =
            visible && !e.picked_cb && e.cb_options[index] != kMoneyOption ? e.cb_options[index] : 0;
        // In a forced treaty, the rows of a CB that costs infamy there have the red frame (the war goal
        // dialog's invalid one); the plain button is hidden under it.
        uintptr_t frame_cb = e.picked_cb && e.picked_cb != kMoneyOption ? e.picked_cb : row_cb;
        bool red =
            visible && e.picks_red[i] && e.budget && frame_cb && treaty::costs_infamy_when_forced(frame_cb);
        bool usable = !visible || e.picked_cb || index >= e.cb_enabled.size() || e.cb_enabled[index];
        show(e.picks[i], visible && !red);
        show(e.picks_red[i], red);
        enable(e.picks[i], usable);
        enable(e.picks_red[i], usable);
        cb_icon(e.pick_icons[i], row_cb);
        if (visible) {
            std::string label = choosing_country(e) ? country_name(e, e.country_options[index])
                                : e.picked_cb       ? place_name(e, e.picked_cb, e.province_options[index])
                                                    : option_name(e, e.cb_options[index]);
            button_text(e.picks[i], label);
            button_text(e.picks_red[i], label);
        }
    }
    show(e.prev, e.page > 0);
    show(e.next, e.page + 1 < pages);
    show(e.back, e.picked_cb != 0);
    refresh_money_edit(e);
}

// The summary of a forced treaty.
void refresh_forced_summary(Editor& e) {
    std::string why = treaty::problem(e.action);
    // Forced, one short line each (the boxes hold one line): the points spent of the budget (red past
    // it); then a problem, else the infamy it costs (past the budget and the red terms), else that they
    // must accept.
    int spent = treaty::points(e.action);
    std::string spent_text =
        spent > e.budget ? "\xA7R" + std::to_string(spent) + "\xA7W" : std::to_string(spent);
    set_text(e.score, replace(replace(e.t("SE_TREATY_DISMANTLE_POINTS"), "$SPENT$", spent_text), "$BUDGET$",
                              std::to_string(e.budget)));
    int infamy = treaty::infamy_past_budget(spent - e.budget) + treaty::forced_terms_infamy(e.action);
    std::string line = why;
    if (line.empty() && infamy > 0) {
        char amount[32];
        std::snprintf(amount, sizeof(amount), "%d.%02d", infamy / 1000, infamy % 1000 / 10);
        line = replace(e.t("SE_TREATY_DISMANTLE_INFAMY"), "$INFAMY$", amount);
    } else if (line.empty()) {
        line = e.t("SE_TREATY_DISMANTLE_FORCED");
    }
    set_text(e.acceptance, replace(line, "$COUNTRY$", country_name(e, e.them)));
    bool gone = !treaty::possible(e.me, e.them); // Impose then only closes it
    if (gone) {
        button_text(e.agree, e.t("SE_TREATY_CANCEL"));
    }
    enable(e.agree, gone || (why.empty() && treaty::can_send(e.action)));
}

// The summary of an ordinary treaty: both sides' points, then a problem or the AI's answer.
void refresh_summary(Editor& e) {
    std::vector<treaty::Term> terms = treaty::terms(e.action);
    int gain = 0, give = 0;
    for (size_t i = 0; i < terms.size(); ++i) {
        (terms[i].actor == e.me ? gain : give) += treaty::term_points(e.action, i);
    }
    std::string why = treaty::problem(e.action);
    std::string score = e.t("SE_TREATY_SCORE");
    score = replace(replace(score, "$GAIN$", std::to_string(gain)), "$GIVE$", std::to_string(give));
    set_text(e.score, score);
    std::string acceptance = why;
    if (why.empty() && !treaty::is_human(e.them)) {
        acceptance = treaty::ai_accepts(e.action, e.them) ? e.t("SE_TREATY_WILL_ACCEPT")
                                                          : e.t("SE_TREATY_WILL_NOT_ACCEPT");
    }
    set_text(e.acceptance, replace(acceptance, "$COUNTRY$", country_name(e, e.them)));
    enable(e.agree, why.empty() && treaty::can_send(e.action));
}

} // namespace

// The pounds typed: its digits (anything else is ignored), at most kMoneyDigits of them.
int64_t typed_pounds(const std::string& text) {
    int64_t pounds = 0;
    size_t digits = 0;
    for (char c : text) {
        if (c >= '0' && c <= '9' && digits < kMoneyDigits) {
            pounds = pounds * 10 + (c - '0');
            ++digits;
        }
    }
    return pounds;
}

void refresh(Editor& e) {
    if (e.budget < 0) {
        refresh_notice(e);
        return;
    }
    e.dirty = false;
    refresh_header(e);
    refresh_terms(e);
    refresh_picker(e);
    if (e.budget) {
        refresh_forced_summary(e);
    } else {
        refresh_summary(e);
    }
}

} // namespace se::features::treaty_ui
