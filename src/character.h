#pragma once
// F1: from Lara's part to Totec's and back; F9: the next one who can play this part (Lara's: her outfits, the Doppelganger, Raziel,
// Kane; Totec's: he himself, Lynch, Kain); and their menus. All are the same change: the player's instance is taken out of the level
// and another player object is born where it stood, by the game's own functions, with its weapons, ammunition, score and health
// carried over by the game's own save of a player.
#include <cstdint>
#include <string>
#include <vector>

namespace Character {
void Init();
bool Available();
std::string Status();        // why it cannot be done now, or what the last request came to; empty: nothing to say
bool Busy();

// The characters: Lara (whatever she wears), Totec, and those of the game's packs.
struct Figure {
    std::string name;
    std::uint16_t object;    // the object played when it is chosen
    bool allowed;            // it can be played: its files are there, a pack's character has its pack
    bool taken;              // another player plays it
    bool current;
};
std::vector<Figure> Figures();
bool RequestFigure(int index);
bool RequestNext();          // F1: whoever was last played of the other part

// Who can play the part that is being played, in F9's order: Lara's outfits (the game's five, the wetsuit when its mod is in the
// game) and the other characters
struct Outfit {
    std::string name, objectName;
    std::uint16_t object;
    bool allowed;            // as above
    bool current;
    bool added;              // the mod's
    bool hers;               // one of Lara's outfits
    std::string note;        // where it is from, or why it cannot be played
};
std::vector<Outfit> Outfits();
bool RequestOutfit(int index);
bool RequestNextOutfit();    // F9
}  // namespace Character
