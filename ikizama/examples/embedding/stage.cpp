// The library `stage` of the embedding example: see stage.h.

#include "stage.h"

#include <iostream>
#include <memory>
#include <string>

using namespace ikizama::embed;

namespace stage {

// The library `stage` (T78a: declared with C++ types): the enum Mood, the class Prop (the properties `name`, read-only,
// and `position`) and its subclass Actor, with a constructor, a method and the property `mood`.
const NativeClass& addStage(NativeRegistry& registry)
{
    Library stage(registry, "stage");
    const auto& mood = stage.enumeration("Mood", {"Calm", "Happy"});
    auto prop = stage.klass<Prop>("Prop")
                    .property("name", [](const Prop& p) { return p.name; })
                    .property(
                        "position",
                        [](const Prop& p) { return p.position; },
                        [](Prop& p, std::int64_t position) { p.position = position; },
                        "Where it stands on the stage.");
    auto actor = stage.klass<Actor>("Actor")
                     .base(prop)
                     .constructor([](std::string name) {
                         Actor actor;
                         actor.name = std::move(name);
                         return actor;
                     })
                     .method("greet", [](const Actor& a) { return "I am " + a.name + "."; })
                     // T78c: the scripts that extend Actor can override `greet`.
                     .overridable({"greet"})
                     // T80: shown by the tools (hover, completion), through the declarations of the module.
                     .document({}, "Someone on the stage: a prop that speaks.")
                     .document("greet", "What the actor says when it meets someone.");
    // A method that writes to the output of the VM, and a property of an enum: declared with Ikizama types.
    actor.native().method("say",
                          Type::function({Type(VariableType::String)}, Type(VariableType::None)),
                          [](NativeContext& context, std::span<const Constant> args) {
                              context.out() << hostData<Actor>(args[0])->name << ": "
                                            << TypeOf<std::string>::from(args[1]) << '\n';
                              context.out().flush();
                              return createConstant();
                          });
    actor.native().property(
        "mood",
        mood.type(),
        [](NativeContext& context, std::span<const Constant> args) {
            return TypeOf<std::int64_t>::to(context, hostData<Actor>(args[0])->mood);
        },
        [](NativeContext&, std::span<const Constant> args) {
            hostData<Actor>(args[0])->mood = TypeOf<std::int64_t>::from(args[1]);
            return createConstant();
        });
    stage.document({}, "The stage of the scenes of the example.").document("Mood", "How an actor feels.");
    return actor.native();
}

} // namespace stage
