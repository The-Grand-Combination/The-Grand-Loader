#pragma once

// The arrows on the map from where the migrants of the choices leave to where they settle. Display only.

namespace se::features::immigration {

// Hooks the settling of migrants and the frame; false (logged) when a site is not the expected one: no arrows
// then, and nothing else changes.
bool install_arrows();

// A game is being entered: the transfers of the last one are forgotten.
void forget_transfers();

} // namespace se::features::immigration
