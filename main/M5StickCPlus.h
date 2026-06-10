#pragma once
// Compatibility stub. The 18 upstream species files include <M5StickCPlus.h>
// and declare `extern TFT_eSprite spr;`, but never actually touch spr or any
// M5 API — they only call the buddy_common helpers (reimplemented against the
// e-paper framebuffer in buddy_render.cpp). These empty types are all that's
// needed for those files to compile unmodified.
class TFT_eSPI {};
class TFT_eSprite {
public:
    TFT_eSprite(TFT_eSPI* = nullptr) {}
};
