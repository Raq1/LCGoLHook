#pragma once
// Menu > General > Birth Instance: an object of the game's list, by its name or its number, made where this machine's player
// stands and facing the same way, with the function the levels' scripts make theirs with. Its file is loaded first if the
// level has not got it. On the game's thread, as the menu is.
#include <string>
#include <vector>

namespace Birth {
void Init();                       // after Engine::Init
bool Available();
bool Busy();                       // one is asked for and not there yet
bool Request(const char* nameOrNumber);
std::string Status();              // how it goes, or why not; empty when there is nothing to say

struct Choice {
    unsigned number;
    std::string name;
};
const std::vector<Choice>& Choices();   // what can be asked for: the list without what has no file, is a playable character or no object
}  // namespace Birth
