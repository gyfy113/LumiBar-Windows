#pragma once
namespace card_color {
constexpr unsigned rgb(int pct, bool charging, bool full) {
    return charging && !full ? 0x1C68C8 :
           pct <= 15 ? 0xBF2D37 : pct <= 30 ? 0xE87519 :
           pct <= 50 ? 0xDAA408 : 0x0C9371;
}
}
