#pragma once
// The scripts and the objects they hold on to (from TRLAU-Menu-Hook, where it was written for Tomb Raider Underworld; the
// layouts are the same in Guardian of Light: 0x5E3900 and 0x4C36C0 are its collector's two walks).
//
// A level's scripts look a player up once, when they start, and keep it in a field, or in a variable of a function that
// waits. Redirect points those at another object. It goes through what the game's own collector goes through, the same way:
//
//   the table of objects, 8 bytes each: flags (1: in use, 2: deleted), the object
//   an object:    +0 its functions, +8 its type, +0xC its fields, 0 once it has ended
//   a type:       +8 its description: +0x18 the type it's based on, +0x2C its fields' descriptions
//   a thread:     +0 its functions, +0x10 its calls, a list: next, the call
//   a call:       +0 1 if it waits in the game's code, +0x18 its variables, +0x1C its function
//   a function:   +0 its prototype (+0xC the arguments' descriptions), +0xC the variables'
//   descriptions: 0x14 bytes each, their count in front of the first: +0 the kind (the low 4 bits
//                 0xB: an object), +0xC where it is (16 bits)
#include <cstdint>

namespace ScriptLinks
{
    using Address = std::uint32_t;

    struct Objects
    {
        Address table, count;
        Address nameFunction;    // the fourth function of every script object, and of nothing else
        Address threadFunctions; // a thread's functions
    };

    inline Address& At(Address address) { return *reinterpret_cast<Address*>(static_cast<std::uintptr_t>(address)); }

    inline int RedirectIn(Address descriptions, Address values, Address from, Address to)
    {
        if (!descriptions || !values) return 0;
        int found = 0;
        Address description = descriptions;
        for (Address left = At(descriptions - 4); left; left--, description += 0x14)
        {
            if ((At(description) & 0xF) != 0xB) continue;
            auto& link = At(values + (At(description + 0xC) & 0xFFFF));
            if (link != from) continue;
            link = to;
            found++;
        }
        return found;
    }

    // How many links to from there were, which go to to now
    inline int Redirect(const Objects& objects, Address from, Address to)
    {
        if (!from || !to || from == to || !objects.table) return 0;
        int found = 0;
        for (Address i = 1; i < objects.count; i++) // (0 stands for none)
        {
            const Address flags = At(objects.table + i * 8), object = At(objects.table + i * 8 + 4);
            if ((flags & 3) != 1 || !object) continue;
            const Address functions = At(object);
            if (functions == objects.threadFunctions)
            {
                for (Address node = At(object + 0x10); node; node = At(node))
                {
                    const Address call = At(node + 4);
                    if (At(call) == 1) continue;
                    const Address function = At(call + 0x1C), variables = At(call + 0x18);
                    found += RedirectIn(At(At(function) + 0xC), variables, from, to);
                    found += RedirectIn(At(function + 0xC), variables, from, to);
                }
            }
            else if (At(functions + 0xC) == objects.nameFunction && At(object + 0xC))
            {
                for (Address type = At(object + 8); type; type = At(At(type + 8) + 0x18))
                    found += RedirectIn(At(At(type + 8) + 0x2C), At(object + 0xC), from, to);
            }
        }
        return found;
    }
}
