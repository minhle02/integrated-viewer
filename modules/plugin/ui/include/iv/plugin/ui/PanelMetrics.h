#pragma once

namespace iv::plugin {

// The sizes of the extension panel's window, in UI units.
constexpr float PANEL_WIDTH = 300.0F;
constexpr float PANEL_MIN_WIDTH = 240.0F;
constexpr float PANEL_MIN_HEIGHT = 160.0F;
// The distance of the window from the top left of the area at first.
constexpr float PANEL_EDGE = 8.0F;
constexpr float PANEL_TITLE_HEIGHT = 30.0F;
// Around the cards, inside the window.
constexpr float PANEL_BODY_PADDING = 8.0F;
constexpr float PANEL_CARD_GAP = 8.0F;
// Inside a card, around what it holds, and the card's title line.
constexpr float PANEL_CARD_PADDING = 6.0F;
constexpr float PANEL_CARD_TITLE_HEIGHT = 20.0F;
// The line that tells why the cards are grey.
constexpr float PANEL_HINT_HEIGHT = 18.0F;

}  // namespace iv::plugin
