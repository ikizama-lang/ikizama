// The preview in design mode: the objects selected, the places where one can be inserted, what is drawn over the component.
#include "preview/preview.h"

#include "items/layouts.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "module/classes.h"
#include "preview/previewobjects.h"

#include <ikizama/core/common/source.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui::preview {

bool PreviewLogic::selectedHas(const Key& key) const
{
    return std::find(m_selected.begin(), m_selected.end(), key) != m_selected.end();
}

void PreviewLogic::tellSelected(WindowId window, const std::optional<std::pair<SourceObject, Item*>>& clicked)
{
    json::Value object;

    if (clicked) {
        object = objectJson(clicked->first, *clicked->second, window);
    }
    else if (!m_selected.empty()) {
        // The one selected first, which stays when another one leaves the selection.
        for (const auto& [shownIn, item] : itemsOf(m_selected.front())) {
            if (auto source = sourceOf(*item); source && source->first.path == m_selected.front().path) {
                object = objectJson(source->first, *source->second, shownIn);
                break;
            }
        }
    }

    json::Value paths = json::Value::makeArray();

    for (const Key& key : m_selected) {
        paths.push(key.path);
    }

    notify("preview/selected", json::Value::makeObject({{"object", std::move(object)}, {"objects", std::move(paths)}}));
}

namespace {

bool isInside(const Item& item, const Item* ancestor)
{
    for (const Item* current = &item; current != nullptr; current = current->parent()) {
        if (current == ancestor) {
            return true;
        }
    }

    return false;
}

double rounded(float value)
{
    return std::round(double(value) * 100) / 100;
}

} // namespace

Item* PreviewLogic::containerOf(const Key& key, Item& item) const
{
    // The parent of an item made by an object written in it.
    const std::string prefix = key.path + "/";
    Item* found = nullptr;
    const std::function<void(Item&)> visit = [&](Item& current) {
        for (const auto& child : current.children()) {
            if (found != nullptr) {
                return;
            }

            if (const ItemAttachment* attachment = child->attachment(); attachment != nullptr) {
                for (const std::string& origin : attachment->sources()) {
                    const auto split = splitOrigin(origin);

                    if (split && split->name == key.name && split->path.starts_with(prefix) &&
                        split->path.find('/', prefix.size()) == std::string::npos) {
                        found = &current;
                        return;
                    }
                }
            }

            visit(*child);
        }
    };
    visit(item);
    return found != nullptr ? found : &item;
}

std::optional<std::size_t> PreviewLogic::writtenIndex(const Key& parent, const Key& child) const
{
    const embed::Program* program = m_reload ? m_reload->program() : nullptr;

    if (program == nullptr) {
        return std::nullopt;
    }

    const auto& sources = program->sources();
    const auto& paths = program->paths();

    for (std::size_t index = 0; index < sources.size() && index < paths.size(); ++index) {
        if (sources[index].name() != parent.name) {
            continue;
        }

        const auto parsed = parseCache().get(paths[index], parent.name, m_reload->textOf(paths[index]));

        if (!parsed) {
            return std::nullopt;
        }

        const compiler::ObjectNode* parentNode = nullptr;
        const compiler::ObjectNode* childNode = nullptr;
        forEachObjectPath(*parsed, [&](const compiler::ObjectNode& node, const std::string& path) {
            if (path == parent.path) {
                parentNode = &node;
            }

            if (path == child.path) {
                childNode = &node;
            }
        });

        if (parentNode == nullptr || childNode == nullptr || childNode->parent != parentNode) {
            return std::nullopt;
        }

        std::size_t written = 0;

        for (const auto& member : parentNode->members) {
            if (member->kind != compiler::ObjectMember::Kind::Object &&
                member->kind != compiler::ObjectMember::Kind::Repeat &&
                member->kind != compiler::ObjectMember::Kind::Condition) {
                continue;
            }

            bool has = member.get() == childNode;

            if (!has) {
                compiler::forEachObject({member},
                                        [&](const compiler::ObjectNode& node) { has = has || &node == childNode; });
            }

            if (has) {
                return written;
            }

            ++written;
        }

        return std::nullopt;
    }

    return std::nullopt;
}

json::Value PreviewLogic::insertionAt(WindowId window, Point point, const Item* dragged)
{
    m_insertion.reset();
    Scene* scene = m_thread->scene(window);

    if (scene == nullptr) {
        return nullptr;
    }

    scene->updateLayout();
    std::optional<std::pair<SourceObject, Item*>> found;

    for (Item* item : scene->input().pick(point)) {
        if (dragged != nullptr && isInside(*item, dragged)) {
            continue;
        }

        auto source = sourceOf(*item);

        if (source && (dragged == nullptr || !isInside(*source->second, dragged))) {
            found = std::move(source);
            break;
        }
    }

    if (!found) {
        return nullptr;
    }

    // Where it goes: into a control that holds what is written in it, into a layout, next to an object of a layout (in
    // its layout), else into the object at a point.
    Key parentKey{found->first.name, found->first.path};
    Item* item = found->second;
    Item* holder = containerOf(parentKey, *item);

    if (holder == item || !holder->contains(holder->mapFromScene(point))) {
        holder = item;

        if (!item->positionsChildren() && item->parent() != nullptr && item->parent()->positionsChildren()) {
            if (auto around = sourceOf(*item->parent());
                around && (dragged == nullptr || !isInside(*around->second, dragged))) {
                found = std::move(around);
                parentKey = Key{found->first.name, found->first.path};
                holder = item->parent();
            }
        }
    }

    Item& container = *holder;
    const Insertion insertion = container.insertionAt(container.mapFromScene(point));
    Rect highlight = insertion.highlight;
    const Point origin = container.mapToScene({highlight.x, highlight.y});
    highlight.x = origin.x;
    highlight.y = origin.y;
    m_insertion = std::pair{window, highlight};
    const char* kind = insertion.kind == Insertion::Kind::Index  ? "index"
                       : insertion.kind == Insertion::Kind::Cell ? "cell"
                                                                 : "position";
    json::Value result = json::Value::makeObject({{"parent", objectJson(found->first, *found->second, window)},
                                                  {"kind", kind},
                                                  {"highlight", rectJson(highlight)}});
    // The place in the text (U35): before the member written in the object that has the child which comes next.
    json::Value place = json::Value::makeObject({{"parent", parentKey.path}});
    json::Value values = json::Value::makeObject();

    if (insertion.kind == Insertion::Kind::Index) {
        result.set("index", insertion.index);
        const auto children = container.children();

        for (std::size_t index = insertion.index; index < children.size(); ++index) {
            if (dragged != nullptr && isInside(*children[index], dragged)) {
                continue;
            }

            const auto source = sourceOf(*children[index]);

            if (!source) {
                continue;
            }

            if (const auto written = writtenIndex(parentKey, Key{source->first.name, source->first.path})) {
                place.set("index", *written);
                break;
            }
        }
    }
    else if (insertion.kind == Insertion::Kind::Cell) {
        result.set("row", insertion.row);
        result.set("column", insertion.column);
        values.set("layout.row", insertion.row);
        values.set("layout.column", insertion.column);
    }
    else {
        const Point position = insertion.position;
        result.set("position", json::Value::makeObject({{"x", rounded(position.x)}, {"y", rounded(position.y)}}));
        values.set("x", rounded(position.x));
        values.set("y", rounded(position.y));
    }

    result.set("place", std::move(place));
    result.set("values", std::move(values));
    return result;
}

void PreviewLogic::reveal(WindowId window, Item& item)
{
    bool changed = false;

    for (Item* child = &item; child->parent() != nullptr; child = child->parent()) {
        auto* stack = dynamic_cast<StackLayout*>(child->parent());

        if (stack == nullptr) {
            continue;
        }

        const auto children = stack->children();
        const auto found = std::find_if(
            children.begin(), children.end(), [&](const auto& candidate) { return candidate.get() == child; });
        const int index = int(found - children.begin());

        if (found != children.end() && stack->currentIndex() != index) {
            choosePage(*stack, index);
            changed = true;
        }
    }

    Scene* scene = m_thread->scene(window);

    if (scene != nullptr) {
        scene->updateLayout();
    }

    item.revealInAncestors({0, 0, item.width(), item.height()});

    if (changed || scene != nullptr) {
        m_thread->requestFrame();
    }
}

void PreviewLogic::choosePage(StackLayout& stack, int index)
{
    // What the page follows (`currentIndex: tabs.currentIndex;`): the value is written there, so that the TabBar shows the
    // same page and the binding stays. Only a plain int: the value of an enum is an int too, with its tag.
    ReactiveGraph& graph = m_thread->graph();
    core::common::NativeContext& context = m_thread->vm().context();

    for (const auto& [owner, key] : graph.bindingSources(stack, LayoutItemProperties::currentIndex)) {
        auto* data = dynamic_cast<module::PropertyData*>(owner);

        if (data == nullptr || key->name != module::PropertyData::valueKey.name ||
            data->value.get().p.data.type != core::common::ConstantType::IkiInt64 ||
            data->value.get().p.data.tag != 0) {
            continue;
        }

        graph.batch([&] { module::propertyTarget(m_module, *data).write(context, module::integer(index)); });
        graph.flush();

        if (stack.currentIndex() == index) {
            return;
        }
    }

    // Nothing to follow (or it does not give the page): the page itself, as a write of the program (its binding breaks).
    stack.setCurrentIndex(index);
    graph.flush();
}

void PreviewLogic::refreshOverlay()
{
    if (m_thread == nullptr) {
        return;
    }

    std::vector<Shown> shown;
    const auto add = [&](const Key& key, int kind) {
        for (const auto& [window, item] : itemsOf(key)) {
            if (Scene* scene = m_thread->scene(window); scene != nullptr) {
                scene->updateLayout();
            }

            shown.push_back(Shown{window, sceneRect(*item), kind});
        }
    };

    if (m_hovered && !selectedHas(*m_hovered)) {
        add(*m_hovered, 1);
    }

    for (const Key& key : m_selected) {
        add(key, 0);
    }

    if (m_insertion) {
        shown.push_back(Shown{m_insertion->first, m_insertion->second, 2});
    }

    if (shown == m_shown) {
        return;
    }

    clearOverlay();
    m_shown = shown;
    const Color accent = Color::rgb(0x2563eb);

    for (const Shown& entry : shown) {
        Scene* scene = m_thread->scene(entry.window);

        if (scene == nullptr) {
            continue;
        }

        auto box = std::make_shared<Rectangle>();
        box->setX(entry.rect.x);
        box->setY(entry.rect.y);
        box->setWidth(std::max(entry.rect.width, 1.0f));
        box->setHeight(std::max(entry.rect.height, 1.0f));

        switch (entry.kind) {
            case 2:
                box->setColor(accent.withAlpha(0.45f));
                break;
            default:
                box->setColor(accent.withAlpha(entry.kind == 0 ? 0.08f : 0.0f));
                box->setBorder(entry.kind == 0 ? 2.0f : 1.0f, accent.withAlpha(entry.kind == 0 ? 1.0f : 0.7f));
                break;
        }

        scene->overlay().appendChild(box);
        m_layers.emplace_back(entry.window, box);
    }

    m_thread->requestFrame();
}

void PreviewLogic::clearOverlay()
{
    for (const auto& [window, layer] : m_layers) {
        if (m_thread->scene(window) != nullptr) {
            layer->removeFromParent();
        }
    }

    if (!m_layers.empty()) {
        m_thread->requestFrame();
    }

    m_layers.clear();
    m_shown.clear();
}

} // namespace ikizama::gui::preview
