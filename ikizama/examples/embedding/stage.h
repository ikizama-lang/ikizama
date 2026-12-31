// The library `stage` of the embedding example (T45, T78a): the classes of the host `stage::Prop` and its subclass
// `stage::Actor`, the enum `stage::Mood`. Also the function of the declarations of the module for the tools (T80:
// ikizama_natives() in CMakeLists.txt calls addStage to write stage.natives.json).

#pragma once

#include <ikizama/embed.h>

#include <cstdint>
#include <string>

namespace stage {

// The data of a prop and of an actor (a prop that speaks), owned by the application. T78a: the data of a subclass
// derives from the data of its base class.
struct Prop
{
    std::string name;
    std::int64_t position = 0;
    virtual ~Prop() = default;
};

struct Actor : Prop
{
    std::int64_t mood = 0;
};

// Adds the module `stage` to the registry; returns the class Actor (the application makes its instances).
const ikizama::embed::NativeClass& addStage(ikizama::embed::NativeRegistry& registry);

} // namespace stage
