#include "module/components.h"

#include "items/scene.h"
#include "module/classes.h"
#include "module/states.h"
#include "module/uimodule.h"
#include "module/views.h"

#include <ikizama/core/common/constant.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;

// The children.

void ChildSlots::trace(core::common::Tracer& tracer) const
{
    for (const Slot& slot : slots) {
        if (slot.group) {
            slot.group->trace(tracer);
        }
    }
}

Item* ChildSlots::last(const Item& parent) const
{
    for (auto slot = slots.rbegin(); slot != slots.rend(); ++slot) {
        if (slot->group) {
            for (auto delegate = slot->group->delegates.rbegin(); delegate != slot->group->delegates.rend();
                 ++delegate) {
                if (Item* item = (*delegate)->children.last(parent); item != nullptr) {
                    return item;
                }
            }
        }
        else if (const auto item = slot->item.lock(); item && item->parent() == &parent) {
            return item.get();
        }
    }

    return nullptr;
}

namespace {

// The last child of the parent before the group, in the order of the slots; true when the group is in them.
bool lastBefore(const ChildSlots& slots, const DynamicChildren& group, const Item& parent, Item*& last)
{
    for (const ChildSlots::Slot& slot : slots.slots) {
        if (slot.group.get() == &group) {
            return true;
        }

        if (slot.group) {
            for (const auto& delegate : slot.group->delegates) {
                if (lastBefore(delegate->children, group, parent, last)) {
                    return true;
                }
            }
        }
        else if (const auto item = slot.item.lock(); item && item->parent() == &parent) {
            last = item.get();
        }
    }

    return false;
}

void insertAfter(Item& parent, const Item* last, const std::shared_ptr<Item>& child)
{
    const auto children = parent.children();
    bool added = false;

    if (last == nullptr && !children.empty()) {
        added = parent.insertChild(0, child);
    }
    else if (last == nullptr || children.back().get() == last) {
        added = parent.appendChild(child);
    }
    else {
        added = parent.insertChild(last->indexInParent() + 1, child);
    }

    if (!added) {
        invalidArgument("an item cannot be a child of itself or of its descendants");
    }
}

// The slots of the children that the components give the item, made at its first repeater or condition (those it has
// already come before).
ChildSlots& slotsOf(UiModule& module, Item& item)
{
    ScriptItem& script = scriptOf(module, item);

    if (!script.slots) {
        script.slots = std::make_unique<ChildSlots>();

        for (const auto& child : item.children()) {
            script.slots->slots.push_back({child, nullptr});
        }
    }

    return *script.slots;
}

// The delegate being made whose children go in the item, nullptr when none.
Making* makingFor(UiModule& module, const Item& parent)
{
    auto& making = module.making();
    return !making.empty() && making.back().parent == &parent ? &making.back() : nullptr;
}

// U23: where the objects written in an item go: those of the `for` of a view, whose code names its content, go in the row
// being made.
Item& placeFor(UiModule& module, Item& parent)
{
    if (!module.making().empty()) {
        if (auto* row = dynamic_cast<ViewRow*>(module.making().back().parent);
            row != nullptr && row->view() != nullptr && &row->view()->contentItem() == &parent) {
            return *row;
        }
    }

    return parent;
}

} // namespace

void DynamicChildren::trace(core::common::Tracer& tracer) const
{
    tracer(source);
    tracer(current);

    for (const auto& maker : makers) {
        tracer(*maker);
    }

    for (const auto& delegate : delegates) {
        tracer(delegate->element);
        delegate->children.trace(tracer);
    }
}

Item* DynamicChildren::before() const
{
    if (made && madeInDelegate) {
        // Known without a walk of the delegates before it (made one by one, the walks would add up to a square).
        return madeAfter;
    }

    Item* last = nullptr;

    if (const ScriptItem* script = scriptOf(*parent); script != nullptr && script->slots) {
        (void)lastBefore(*script->slots, *this, *parent, last);
    }

    return last;
}

void DynamicChildren::update()
{
    embed::Vm* vm = module->vm();

    if (vm == nullptr) {
        return;
    }

    const auto keep = parent->shared_from_this();
    // What the source reads is what the effect depends on.
    const Constant function = source.get();

    if (isNone(function)) {
        // Its item was collected, and goes soon.
        return;
    }

    auto result = [&] {
        const Work work(*module, WorkKind::Binding, function, parent, nullptr, condition ? "if" : "for");
        return vm->invokeConstant(function);
    }();

    if (!result.ok()) {
        module->reportError(result.error());
        return;
    }

    NativeContext& context = vm->machine();
    current.set(context, result.value());

    // U23: it changes with the model.
    if (const auto model = modelOf(*module, result.value()); model != nullptr) {
        model->refresh();
        track(*module, *model, ModelData::itemsKey);
    }

    // The handlers of the objects it makes run once they are in their places (while a component is made, with its own).
    const std::size_t mark = module->completedMark();
    const bool outermost = module->making().empty() && !made;
    module->graph().untracked([&] {
        if (condition) {
            select(context, asInt(current.get()));
        }
        else {
            // A copy: what is made may change the list. U23: the elements of a model.
            std::vector<Constant> elements;

            if (const auto model = modelOf(*module, current.get()); model != nullptr) {
                for (std::size_t index = 0; index < model->count(); ++index) {
                    elements.push_back(model->at(index));
                }
            }
            else {
                elements = asList(current.get());
            }

            repeat(context, elements);
        }
    });

    if (outermost) {
        module->complete(mark);
    }
}

void DynamicChildren::repeat(NativeContext& context, const std::vector<Constant>& elements)
{
    // The elements that stay at the beginning and at the end keep their objects (and their state).
    const std::size_t shorter = std::min(delegates.size(), elements.size());
    std::size_t prefix = 0;

    while (prefix < shorter && sameValue(delegates[prefix]->element.get(), elements[prefix])) {
        ++prefix;
    }

    std::size_t suffix = 0;

    while (suffix < shorter - prefix && (!indexed || delegates.size() == elements.size()) &&
           sameValue(delegates[delegates.size() - 1 - suffix]->element.get(), elements[elements.size() - 1 - suffix])) {
        ++suffix;
    }

    const std::size_t oldCount = delegates.size() - prefix - suffix;
    const std::size_t count = elements.size() - prefix - suffix;

    if (oldCount == 0 && count == 0) {
        return;
    }

    // Between them, without the index, the elements still there keep their objects too, the ones that do not move
    // (the longest run in the old order: the filter of a list removes or inserts without moving the others).
    std::vector<std::ptrdiff_t> kept(count, -1);

    if (!indexed && oldCount > 0 && count > 0) {
        kept = keptDelegates(prefix, oldCount, elements, prefix, count);
    }

    std::vector<bool> stays(oldCount, false);

    for (const std::ptrdiff_t old : kept) {
        if (old >= 0) {
            stays[std::size_t(old)] = true;
        }
    }

    std::vector<std::unique_ptr<Delegate>> middle(count);

    for (std::size_t index = 0; index < oldCount; ++index) {
        auto& delegate = delegates[prefix + index];

        if (!stays[index]) {
            removeDelegate(*module, *parent, *delegate);
        }
    }

    for (std::size_t index = 0; index < count; ++index) {
        if (kept[index] >= 0) {
            middle[index] = std::move(delegates[prefix + std::size_t(kept[index])]);
        }
        else {
            // In their places first: what is made looks for what comes before it there. They hold the elements too.
            middle[index] = std::make_unique<Delegate>();
            middle[index]->element.set(context, elements[prefix + index]);
        }
    }

    const auto first = delegates.begin() + std::ptrdiff_t(prefix);
    delegates.erase(first, first + std::ptrdiff_t(oldCount));
    delegates.insert(delegates.begin() + std::ptrdiff_t(prefix),
                     std::make_move_iterator(middle.begin()),
                     std::make_move_iterator(middle.end()));
    if (count == std::size_t(std::count_if(kept.begin(), kept.end(), [](std::ptrdiff_t old) { return old >= 0; }))) {
        return;
    }

    Item* last = before();

    for (std::size_t index = 0; index < prefix; ++index) {
        if (Item* item = delegates[prefix - 1 - index]->children.last(*parent); item != nullptr) {
            last = item;
            break;
        }
    }

    for (std::size_t index = prefix; index < prefix + count; ++index) {
        if (kept[index - prefix] >= 0) {
            if (Item* item = delegates[index]->children.last(*parent); item != nullptr) {
                last = item;
            }
        }
        else {
            make(context, index, *makers.front(), {integer(std::int64_t(index)), elements[index]}, last);
        }
    }
}

namespace {

// A hash that agrees with sameValue(): the text of a string, the object of the others.
std::size_t valueHash(const Constant& value)
{
    const auto& data = value.p.data;

    switch (data.type) {
        case ConstantType::IkiNone:
            return 0;
        case ConstantType::IkiBool:
            return data.as.ikiBool ? 1 : 2;
        case ConstantType::IkiInt64:
            return std::hash<std::int64_t>{}(data.as.ikiInt64);
        case ConstantType::IkiReal64:
            // 0.0 and -0.0 are the same value.
            return data.as.ikiReal64 == 0 ? 3 : std::hash<double>{}(data.as.ikiReal64);
        case ConstantType::IkiObject:
            break;
    }

    const auto* object = data.as.ikiObject;

    if (object != nullptr && (object->type() == core::common::IkiObjectType::RawString ||
                              object->type() == core::common::IkiObjectType::Bytes)) {
        return std::hash<std::string_view>{}(*object->toRawStringPtr());
    }

    return std::hash<const void*>{}(object);
}

} // namespace

std::vector<std::ptrdiff_t> DynamicChildren::keptDelegates(std::size_t oldStart,
                                                           std::size_t oldCount,
                                                           const std::vector<Constant>& elements,
                                                           std::size_t start,
                                                           std::size_t count) const
{
    // Each new element takes the first old delegate of the same value not taken yet.
    std::unordered_multimap<std::size_t, std::size_t> byHash;
    byHash.reserve(oldCount);

    for (std::size_t index = 0; index < oldCount; ++index) {
        byHash.emplace(valueHash(delegates[oldStart + index]->element.get()), index);
    }

    std::vector<std::ptrdiff_t> matched(count, -1);
    std::vector<bool> taken(oldCount, false);

    for (std::size_t index = 0; index < count; ++index) {
        const Constant& element = elements[start + index];
        auto [from, to] = byHash.equal_range(valueHash(element));
        std::size_t best = oldCount;
        auto chosen = to;

        for (auto entry = from; entry != to; ++entry) {
            if (!taken[entry->second] && entry->second < best &&
                sameValue(delegates[oldStart + entry->second]->element.get(), element)) {
                best = entry->second;
                chosen = entry;
            }
        }

        if (chosen != to) {
            taken[best] = true;
            matched[index] = std::ptrdiff_t(best);
            byHash.erase(chosen);
        }
    }

    // Of those, the longest run increasing in the old order stays where it is (patience sorting); the others are made
    // again in their new places.
    std::vector<std::size_t> tails;
    std::vector<std::ptrdiff_t> previous(count, -1);

    for (std::size_t index = 0; index < count; ++index) {
        if (matched[index] < 0) {
            continue;
        }

        const auto place =
            std::lower_bound(tails.begin(), tails.end(), matched[index], [&](std::size_t tail, std::ptrdiff_t old) {
                return matched[tail] < old;
            });
        if (place != tails.begin()) {
            previous[index] = std::ptrdiff_t(*(place - 1));
        }

        if (place == tails.end()) {
            tails.push_back(index);
        }
        else {
            *place = index;
        }
    }

    std::vector<std::ptrdiff_t> kept(count, -1);

    for (std::ptrdiff_t index = tails.empty() ? -1 : std::ptrdiff_t(tails.back()); index >= 0;
         index = previous[std::size_t(index)]) {
        kept[std::size_t(index)] = matched[std::size_t(index)];
    }

    return kept;
}

void DynamicChildren::select(NativeContext& context, std::int64_t chosen)
{
    if (chosen == branch) {
        return;
    }

    for (const auto& delegate : delegates) {
        removeDelegate(*module, *parent, *delegate);
    }

    delegates.clear();
    branch = chosen;

    if (chosen < 0 || std::size_t(chosen) >= makers.size()) {
        return;
    }

    delegates.push_back(std::make_unique<Delegate>());
    Item* last = before();
    make(context, 0, *makers[std::size_t(chosen)], {}, last);
}

void DynamicChildren::make(
    NativeContext&, std::size_t index, const TracedValue& maker, std::vector<Constant> arguments, Item*& last)
{
    auto& making = module->making();
    making.push_back({parent, delegates[index].get(), last});
    struct Pop
    {
        std::vector<Making>& making;
        ~Pop()
        {
            making.pop_back();
        }
    } pop{making};
    const Constant function = maker.get();
    const Work work(*module, WorkKind::Element, function, parent, nullptr, condition ? "if" : "for");
    auto result = module->vm()->invokeConstant(function, arguments);
    last = making.back().last;

    if (!result.ok()) {
        module->reportError(result.error());
    }
}

void removeDelegate(UiModule& module, Item& parent, Delegate& delegate)
{
    for (const auto& weak : delegate.groups) {
        if (const auto group = weak.lock()) {
            group->dispose();
        }
    }

    for (const auto& weak : delegate.views) {
        if (const auto rows = weak.lock()) {
            rows->dispose();
        }
    }

    // Before the bindings: the ones that the states suspended come back, and go with the others.
    for (const auto& made : delegate.states) {
        if (const auto life = made.life.lock(); life != nullptr && made.reactions->states) {
            made.reactions->states->leave();
        }
    }

    for (const auto& binding : delegate.bindings) {
        if (const auto life = binding.life.lock()) {
            module.graph().unbind(*binding.owner, *binding.key);
        }
    }

    for (const auto& handler : delegate.handlers) {
        if (const auto life = handler.life.lock()) {
            handler.reactions->removeHandler(handler.id);
        }
    }

    for (const ChildSlots::Slot& slot : delegate.children.slots) {
        if (const auto item = slot.item.lock(); item && item->parent() == &parent) {
            parent.removeChild(*item);
        }
    }
}

void DynamicChildren::dispose()
{
    effect.reset();

    for (const auto& delegate : delegates) {
        removeDelegate(*module, *parent, *delegate);
    }

    delegates.clear();
}

// The bindings.

void bindFunction(UiModule& module,
                  NativeContext& context,
                  const BindingTarget& target,
                  const Constant& function,
                  std::span<const ReactiveGraph::Dependency> dependencies)
{
    auto held = target.reactions->keepBinding(context, function);
    module.graph().bindWith(
        *target.owner,
        *target.key,
        [&module, held, write = target.write, key = target.key](const reactive::Binding& self) {
            embed::Vm* vm = module.vm();

            if (vm == nullptr) {
                return;
            }

            const Constant function = held->get();

            if (isNone(function)) {
                // Its object was collected, and goes soon.
                return;
            }

            const Work work(module,
                            WorkKind::Binding,
                            function,
                            self.target != nullptr ? self.target->observable : self.subject,
                            key);
            auto result = vm->invokeConstant(function);

            if (!result.ok()) {
                module.reportError(result.error());
                return;
            }

            if (self.detached()) {
                return;
            }

            try {
                write(vm->machine(), result.value());
            } catch (const NativeError& error) {
                module.reportGuiError(error.code(), error.message());
            }
        },
        dependencies);
}

namespace {

// The item of a value, nullptr for anything else.
Item* itemIn(const UiModule& module, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);
    return instance != nullptr && instance->klass()->isOrDerivesFrom(module.classes().item->qualifiedName())
               ? UiModule::itemOf(value)
               : nullptr;
}

ReactiveGraph::Dependency dependencyOn(UiModule& module, const Constant& object, const std::string& name)
{
    const auto* klass = core::common::hostInstanceOf(object)->klass();

    if (klass == module.classes().property) {
        const BindingTarget target = propertyTarget(module, valueOf<PropertyData>(object));
        return module.graph().dependency(*target.owner, *target.key);
    }

    if (const ScriptProperty* property = module.classes().findProperty(*klass, name);
        property != nullptr && property->key != nullptr) {
        return module.graph().dependency(*UiModule::itemOf(object), *property->key);
    }

    if (const auto key = windowKey(object, name); key.first != nullptr) {
        return module.graph().dependency(*key.first, *key.second);
    }

    if (const ObjectProperty* property = module.classes().findObjectProperty(*klass, name);
        property != nullptr && property->key != nullptr) {
        return module.graph().dependency(*scriptObjectOf(module.classes(), object), *property->key);
    }

    if (const auto key = appearanceKey(object, name); key.first != nullptr) {
        return module.graph().dependency(*key.first, *key.second);
    }

    throw NativeError("U0005", "the property `" + name + "` cannot be followed");
}

void addChild(UiModule& module, NativeContext& context, const Constant& parentValue, const Constant& childValue)
{
    // U15: a part of a group of animations.
    if (addAnimationPart(module, context, parentValue, childValue)) {
        return;
    }

    // U27: the menu of a tray icon.
    if (addTrayMenu(module, context, parentValue, childValue)) {
        return;
    }

    Item& parent = placeFor(module, *UiModule::itemOf(parentValue));
    Item* child = itemIn(module, childValue);

    if (child == nullptr) {
        // U23: a column of the table around it.
        if (addTableColumn(module, parentValue, childValue)) {
            return;
        }

        // U25: an action, whose shortcut works where the item around it is.
        if (auto action = actionOf(module.classes(), childValue); action != nullptr) {
            parent.addAction(std::move(action));
        }

        // U26: a drag, of the item around it.
        if (auto drag = dragOf(module.classes(), childValue); drag != nullptr) {
            parent.setDrag(std::move(drag));
        }

        // A component of values in a tree, an animation (U15): alive while the item around it is.
        (void)scriptOf(module, parent).reactions.hold(context, childValue);
        ownAnimation(module, childValue, parent);
        return;
    }

    const auto held = child->shared_from_this();

    // U23: a scroll bar written in a Flickable is its own: over the content, at its edge.
    if (auto* bar = dynamic_cast<ScrollBar*>(child); bar != nullptr && parent.parent() != nullptr) {
        if (auto* flickable = dynamic_cast<Flickable*>(parent.parent());
            flickable != nullptr && &flickable->contentItem() == &parent) {
            flickable->takeScrollBar(std::static_pointer_cast<ScrollBar>(held));
            return;
        }
    }

    if (Making* making = makingFor(module, parent); making != nullptr) {
        insertAfter(parent, making->last, held);
        making->last = child;
        making->delegate->children.slots.push_back({held, nullptr});
        return;
    }

    if (!parent.appendChild(held)) {
        invalidArgument("an item cannot be a child of itself or of its descendants");
    }

    if (const ScriptItem* script = scriptOf(parent); script != nullptr && script->slots) {
        script->slots->slots.push_back({held, nullptr});
    }
}

void addGroup(UiModule& module, Item& around, const std::shared_ptr<DynamicChildren>& group)
{
    Item& parent = placeFor(module, around);
    group->module = &module;
    group->parent = &parent;
    Making* making = makingFor(module, parent);
    (making != nullptr ? making->delegate->children : slotsOf(module, parent)).slots.push_back({{}, group});

    if (!module.making().empty()) {
        module.making().back().delegate->groups.push_back(group);
    }

    const std::size_t depth = module.making().size();
    group->made = true;
    group->madeInDelegate = making != nullptr;
    group->madeAfter = making != nullptr ? making->last : nullptr;
    module.graph().untracked([&] { module.graph().structure(group->effect, [raw = group.get()] { raw->update(); }); });
    group->made = false;
    group->madeInDelegate = false;
    group->madeAfter = nullptr;

    // What comes after it, in the delegate being made.
    if (making != nullptr) {
        Making& outer = module.making()[depth - 1];

        for (auto delegate = group->delegates.rbegin(); delegate != group->delegates.rend(); ++delegate) {
            if (Item* last = (*delegate)->children.last(parent); last != nullptr) {
                outer.last = last;
                break;
            }
        }
    }
}

// U23: the rows go in the content of the view, where the `for` is among its objects.
void addRows(UiModule& module, NativeContext&, ItemView& view, const std::shared_ptr<ScriptRows>& rows)
{
    ScriptItem& script = scriptOf(module, view);

    if (script.rows != nullptr && view.model() != nullptr) {
        throw NativeError("U0014", "the view has rows already: one `for`, or one `setRows()`");
    }

    Item& content = view.contentItem();
    const auto marker = view.marker();

    if (marker->parent() == &content) {
        content.removeChild(*marker);
    }

    if (Making* making = makingFor(module, content); making != nullptr) {
        insertAfter(content, making->last, marker);
        making->last = marker.get();
        making->delegate->children.slots.push_back({marker, nullptr});
    }
    else {
        content.appendChild(marker);

        if (const ScriptItem* around = scriptOf(content); around != nullptr && around->slots) {
            around->slots->slots.push_back({marker, nullptr});
        }
    }

    if (!module.making().empty()) {
        module.making().back().delegate->views.push_back(rows);
    }

    script.rows = rows;
}

} // namespace

BindingTarget bindingTargetOf(UiModule& module, NativeContext& context, const Constant& object, const std::string& name)
{
    const auto* instance = core::common::hostInstanceOf(object);
    const NativeClass* klass = instance != nullptr ? instance->klass() : nullptr;
    const UiModule::Classes& classes = module.classes();

    if (klass == classes.property) {
        return propertyTarget(module, valueOf<PropertyData>(object));
    }

    if (klass != nullptr) {
        if (const ScriptProperty* property = classes.findProperty(*klass, name); property != nullptr) {
            return itemTarget(module, *UiModule::itemOf(object), *property);
        }

        // U15: an animation.
        if (const ObjectProperty* property = classes.findObjectProperty(*klass, name); property != nullptr) {
            return objectTarget(module, *scriptObjectOf(classes, object), *property);
        }

        if (const ViewProperty* property = classes.findViewProperty(*klass, name); property != nullptr) {
            return viewTarget(module, context, object, *property);
        }

        if (klass == classes.window) {
            if (auto target = windowTarget(module, object, name)) {
                return *target;
            }
        }
    }

    throw NativeError("U0005",
                      "the property `" + name + "` of `" + (klass != nullptr ? klass->qualifiedName() : RawString()) +
                          "` cannot be bound");
}

std::vector<ReactiveGraph::Dependency> dependenciesOf(UiModule& module, const Constant& given)
{
    std::vector<ReactiveGraph::Dependency> dependencies;

    if (!isNone(given)) {
        const auto& list = asList(given);
        dependencies.reserve(list.size() / 2);

        for (std::size_t index = 0; index + 1 < list.size(); index += 2) {
            dependencies.push_back(dependencyOn(module, list[index], asString(list[index + 1])));
        }
    }

    return dependencies;
}

void addComponents(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    const auto t = Type::typeParameter("T", "T");
    const auto v = Type::typeParameter("V", "V");
    const auto itemType = classes.item->type();
    const auto generic = [](std::vector<Type> parameters, std::vector<Type> types) {
        return Type::genericFunction(std::move(parameters), std::move(types), NONE);
    };

    // U15: the motions of the behaviors, the colors they animate, the animations as objects of a tree.
    // U23: the views, whose `for` calls `$view`; the models that a `for` goes over; the columns of a table.
    ui.components(
        {"Item",
         "Property",
         "Signal",
         "Motion",
         {"Color"},
         {"Animation", "TableColumn", "FileDialog", "MessageDialog", "Action", "Drag", "TrayIcon", "Notification"},
         "ItemView",
         "Model",
         // U35: declared by UiModule.
         "metadata",
         "palette"});

    // An object of a tree was made: its name (its `id`) and where it is written.
    ui.add("$object",
           generic({t}, {t, STRING, STRING}),
           [&module](NativeContext&, Args args) {
               Item* item = itemIn(module, args[0]);

               if (item == nullptr) {
                   const auto root = windowRoot(args[0]);
                   item = root.get();
               }

               if (item != nullptr) {
                   if (const auto& name = asString(args[1]); !name.empty()) {
                       item->setName(std::string(name));
                   }

                   if (const auto& origin = asString(args[2]); !origin.empty()) {
                       scriptOf(module, *item).origins.emplace_back(origin);
                   }
               }

               return none();
           },
           {"object", "name", "origin"});
    // `name: value;`: the object and the property, the function of the value, and the properties it reads (the objects and
    // the names, one after the other) when the compiler knows them.
    ui.add("$bind",
           generic({t, v}, {t, STRING, fn({}, v), optional(Type::list(t))}),
           [&module](NativeContext& context, Args args) {
               const BindingTarget target = bindingTargetOf(module, context, args[0], asString(args[1]));

               if (!isNone(args[3]) && asList(args[3]).empty()) {
                   // Nothing to follow: the value, once.
                   auto result = module.vm()->invokeConstant(args[2]);

                   if (!result.ok()) {
                       module.reportError(result.error());
                       return none();
                   }

                   target.owner->propertyWritten(*target.key);
                   target.write(context, result.value());
                   return none();
               }

               bindFunction(module, context, target, args[2], dependenciesOf(module, args[3]));

               if (!module.making().empty()) {
                   module.making().back().delegate->bindings.push_back({target.life, target.owner, target.key});
               }

               return none();
           },
           {"object", "property", "function", "dependencies"});
    // `onWidthChanged(value) { ... }`.
    ui.add("$onChanged",
           generic({t, v}, {t, STRING, fn({v}, NONE)}),
           [&module](NativeContext& context, Args args) {
               const auto made = connectChanges(module, context, args[0], asString(args[1]), args[2]);

               if (!module.making().empty()) {
                   module.making().back().delegate->handlers.push_back(made);
               }

               return none();
           },
           {"object", "property", "handler"});
    // `onCompleted`: kept until the outermost component is made, then run.
    ui.add("$completed", fn({fn({}, NONE)}, NONE), [&module](NativeContext&, Args args) {
        module.addCompleted(args[0]);
        return none();
    });
    ui.add("$mark", fn({}, INT), [&module](NativeContext&, Args) {
        return integer(std::int64_t(module.completedMark()));
    });
    ui.add("$complete", Type::genericFunction({t}, {INT, t}, t), [&module](NativeContext&, Args args) {
        module.complete(std::size_t(asInt(args[0])));
        return args[1];
    });
    // The container of a ui::Property changed in place (`items.push(x)`).
    ui.add("$touched",
           generic({t}, {t}),
           [](NativeContext&, Args args) {
               valueOf<PropertyData>(args[0]).propertyChanged(PropertyData::valueKey);
               return none();
           },
           {"property"});
    // U21: a component writes its own property `#[input]`: what the user changed. The value changes, the binding that the
    // property was given stays (it writes again when what it reads changes).
    ui.add("$input",
           Type::genericFunction({v}, {classes.property->type().withTypeArguments({v}), v}, v),
           [&module](NativeContext& context, Args args) {
               auto& data = valueOf<PropertyData>(args[0]);
               // A binding that waits goes first: it must not undo the change.
               (void)module.graph().untracked([&] {
                   return module.graph().read(data, PropertyData::valueKey, [&data] { return data.value.get(); });
               });
               data.written = data.written || module.recordingWrites();

               if (!sameValue(data.value.get(), args[1])) {
                   data.value.set(context, args[1]);
                   data.propertyChanged(PropertyData::valueKey);
               }

               return args[1];
           },
           {"property", "value"});
    // U15: the parent is an item, or a group of animations.
    const auto u = Type::typeParameter("U", "U");
    ui.add("$add",
           generic({u, t}, {u, t}),
           [&module](NativeContext& context, Args args) {
               addChild(module, context, args[0], args[1]);
               return none();
           },
           {"parent", "child"});
    ui.add("$repeat",
           generic({t}, {itemType, fn({}, Type::list(t)), fn({INT, t}, NONE), BOOL}),
           [&module](NativeContext& context, Args args) {
               auto group = std::make_shared<DynamicChildren>();
               group->source.set(context, args[1]);
               group->makers.push_back(std::make_unique<TracedValue>(context, args[2]));
               group->indexed = asBool(args[3]);
               addGroup(module, *UiModule::itemOf(args[0]), group);
               return none();
           },
           {"parent", "elements", "make", "indexed"});
    // U23: the `for` of a view: the function is called for a row with the index and the element as ui::Property values.
    ui.add("$view",
           generic({t, v},
                   {itemType,
                    fn({}, v),
                    fn({classes.property->type().withTypeArguments({INT}), classes.property->type()}, NONE),
                    BOOL}),
           [&module](NativeContext& context, Args args) {
               auto& view = static_cast<ItemView&>(*UiModule::itemOf(args[0]));
               const auto rows = std::make_shared<ScriptRows>(module, view, ScriptRows::Maker::Component);
               addRows(module, context, view, rows);
               rows->follow(context, args[1], args[2]);
               return none();
           },
           {"view", "elements", "make", "indexed"});
    ui.add("$select",
           fn({itemType, fn({}, INT), Type::list(fn({}, NONE))}, NONE),
           [&module](NativeContext& context, Args args) {
               auto group = std::make_shared<DynamicChildren>();
               group->condition = true;
               group->source.set(context, args[1]);

               for (const Constant& maker : asList(args[2])) {
                   group->makers.push_back(std::make_unique<TracedValue>(context, maker));
               }

               addGroup(module, *UiModule::itemOf(args[0]), group);
               return none();
           },
           {"parent", "branch", "make"});
    // The component of a program: an item gets a window of its size, which it fills.
    ui.add("$show",
           generic({t}, {t}),
           [&module, &classes](NativeContext& context, Args args) {
               Item* item = itemIn(module, args[0]);

               if (item == nullptr) {
                   return none();
               }

               const auto sized = [](float value, double otherwise) {
                   return module::real(value >= 1 ? std::ceil(double(value)) : otherwise);
               };
               const auto title = scriptOf(module, *item).className();
               const std::array<Constant, 9> options{
                   context.makeString(RawString(title.empty() ? std::string(item->typeName()) : title)),
                   sized(item->width(), 640),
                   sized(item->height(), 480),
                   boolean(true),
                   none(),
                   module::real(0),
                   module::real(0),
                   none(),
                   boolean(false)};
               const Constant window = classes.window->constructorFunction()->implementation(context, options);
               item->setAnchors(Anchors::fill(nullptr));
               windowRoot(window)->appendChild(item->shared_from_this());
               return none();
           },
           {"component"});
}

} // namespace ikizama::gui::module
