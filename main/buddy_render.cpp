#include "buddy.h"
#include "buddy_common.h"
#include "epd_driver.h"
#include "stats.h"
#include <string.h>

// e-paper reimplementation of the upstream buddy renderer. The 18 species
// files are used unmodified; only these shared helpers change backend from
// TFT_eSPI sprites to the 2-bit framebuffer (g_fb). No 5fps animation — each
// state renders one static frame, pushed only when the state changes.

// ──────────────── shared geometry (tuned for 200x200) ────────────────
const int BUDDY_X_CENTER  = 100;
const int BUDDY_CANVAS_W  = 200;
const int BUDDY_Y_BASE    = 24;
const int BUDDY_Y_OVERLAY = 6;
const int BUDDY_CHAR_W    = 6;
const int BUDDY_CHAR_H    = 8;

// ──────────────── shared colors (original RGB565; mapped to 4-color) ──────
const uint16_t BUDDY_BG     = 0x0000;
const uint16_t BUDDY_HEART  = 0xF810;
const uint16_t BUDDY_DIM    = 0x8410;
const uint16_t BUDDY_YEL    = 0xFFE0;
const uint16_t BUDDY_WHITE  = 0xFFFF;
const uint16_t BUDDY_CYAN   = 0x07FF;
const uint16_t BUDDY_GREEN  = 0x07E0;
const uint16_t BUDDY_PURPLE = 0xA01F;
const uint16_t BUDDY_RED    = 0xF800;
const uint16_t BUDDY_BLUE   = 0x041F;

// Home screen draws at 2x; peek (info screens) at 1x.
static uint8_t _scale = 2;
static int _curX = 0, _curY = 0;
static uint8_t _curInk = EPD_BLACK;

// ──────────────── rendering helpers (framebuffer backend) ────────────────
void buddyPrintLine(const char* line, int yPx, uint16_t color, int xOff) {
    const char* s = line;
    int len = (int)strlen(line);
    if (_scale > 1) {
        while (len && s[len-1] == ' ') len--;
        while (len && *s == ' ') { s++; len--; }
    }
    char tmp[48];
    if (len > 47) len = 47;
    memcpy(tmp, s, len); tmp[len] = 0;
    int w = len * BUDDY_CHAR_W * _scale;
    int x = BUDDY_X_CENTER - w / 2 + xOff * _scale;
    fbText(x, yPx, tmp, rgb565ToInk(color), _scale);
}

void buddyPrintSprite(const char* const* lines, uint8_t nLines, int yOffset, uint16_t color, int xOff) {
    int yBase = BUDDY_Y_BASE * _scale - (_scale - 1) * 14;
    for (uint8_t i = 0; i < nLines; i++)
        buddyPrintLine(lines[i], yBase + (yOffset + i * BUDDY_CHAR_H) * _scale, color, xOff);
}

void buddySetCursor(int x, int y) {
    _curX = BUDDY_X_CENTER + (x - BUDDY_X_CENTER) * _scale;
    _curY = y * _scale;
}
void buddySetColor(uint16_t fg) { _curInk = rgb565ToInk(fg); }
void buddyPrint(const char* s) {
    fbText(_curX, _curY, s, _curInk, _scale);
    _curX += (int)strlen(s) * BUDDY_CHAR_W * _scale;
}

// ──────────────── species registry (same set as upstream) ────────────────
extern const Species CAPYBARA_SPECIES, DUCK_SPECIES, GOOSE_SPECIES, BLOB_SPECIES,
    CAT_SPECIES, DRAGON_SPECIES, OCTOPUS_SPECIES, OWL_SPECIES, PENGUIN_SPECIES,
    TURTLE_SPECIES, SNAIL_SPECIES, GHOST_SPECIES, AXOLOTL_SPECIES, CACTUS_SPECIES,
    ROBOT_SPECIES, RABBIT_SPECIES, MUSHROOM_SPECIES, CHONK_SPECIES;

static const Species* SPECIES_TABLE[] = {
    &CAPYBARA_SPECIES, &DUCK_SPECIES, &GOOSE_SPECIES, &BLOB_SPECIES,
    &CAT_SPECIES, &DRAGON_SPECIES, &OCTOPUS_SPECIES, &OWL_SPECIES,
    &PENGUIN_SPECIES, &TURTLE_SPECIES, &SNAIL_SPECIES, &GHOST_SPECIES,
    &AXOLOTL_SPECIES, &CACTUS_SPECIES, &ROBOT_SPECIES, &RABBIT_SPECIES,
    &MUSHROOM_SPECIES, &CHONK_SPECIES,
};
static const uint8_t N_SPECIES = sizeof(SPECIES_TABLE) / sizeof(SPECIES_TABLE[0]);
static uint8_t currentSpeciesIdx = 0;
static uint32_t s_frame = 0;

void buddyInit() {
    s_frame = 0;
    uint8_t saved = speciesIdxLoad();
    currentSpeciesIdx = (saved < N_SPECIES) ? saved : 0;
}
void buddySetSpeciesIdx(uint8_t idx) { if (idx < N_SPECIES) currentSpeciesIdx = idx; }
void buddySetSpecies(const char* name) {
    for (uint8_t i = 0; i < N_SPECIES; i++)
        if (strcmp(SPECIES_TABLE[i]->name, name) == 0) { currentSpeciesIdx = i; return; }
}
const char* buddySpeciesName() { return SPECIES_TABLE[currentSpeciesIdx]->name; }
uint8_t buddySpeciesCount() { return N_SPECIES; }
uint8_t buddySpeciesIdx() { return currentSpeciesIdx; }
void buddyNextSpecies() {
    currentSpeciesIdx = (currentSpeciesIdx + 1) % N_SPECIES;
    speciesIdxSave(currentSpeciesIdx);
}
void buddySetPeek(bool peek) { _scale = peek ? 1 : 2; }
void buddyInvalidate() {}
void buddyRenderTo(TFT_eSPI*, uint8_t) {}

// Render one static frame of the current species in the given state into g_fb.
// Caller is responsible for clearing g_fb and pushing to the panel.
void buddyRenderFrame(uint8_t personaState) {
    if (personaState >= 7) personaState = 1;     // fall back to idle
    const Species* sp = SPECIES_TABLE[currentSpeciesIdx];
    if (sp->states[personaState]) sp->states[personaState](s_frame);
    s_frame++;                                   // vary representative pose over time
}

void buddyTick(uint8_t personaState) { buddyRenderFrame(personaState); }
