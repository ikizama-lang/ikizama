// U23b: ui::TreeModel<T> (docs/lists.md, "Trees"): the elements of a tree that are shown, a row each, the ones inside an
// open one after it. What an element has inside it is given by a function of the program, called when it is needed: a node
// is made for each element met so far, with its children once they were asked, and stays while its element is there, open
// or not (what was open in a branch is open again with it; one that goes and comes back is as it was). The rows are a plain list of the nodes shown: a change moves a
// part of it.
//
// The children of a node are followed as the elements of a view are: a `list<T>` is compared with the one before when the
// properties that the function read change (an effect of the graph per node, only when it read some); a `ui::Model<T>`
// tells its changes itself. What the program changes without telling (a plain field) is asked again when the node is
// opened again, touched or refreshed.
#include "module/models.h"
#include "module/objectclass.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <unordered_map>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;
using core::common::WeakValue;

namespace {

class TreeData final
    : public ModelData
    , public TreeLevels
{
public:
    TreeData(UiModule& module) : ModelData(module)
    {
        // The one at the top is not a row: its children are.
        m_root.depth = NoIndex;
        m_root.loaded = true;
        m_root.expanded = true;
    }
    ~TreeData() override
    {
        // Not one in the other: a branch may be very deep.
        for (std::unique_ptr<Node>& child : m_root.children) {
            m_graveyard.push_back(std::move(child));
        }

        for (std::size_t next = 0; next < m_graveyard.size(); ++next) {
            Node& node = *m_graveyard[next];
            forgetModel(node);
            std::vector<std::unique_ptr<Node>> children = std::move(node.children);
            std::move(children.begin(), children.end(), std::back_inserter(m_graveyard));
        }

        forgetModel(m_root);
    }

    void start(NativeContext& context, const Constant& roots, const Constant& children, const Constant& opens)
    {
        m_childrenOf.set(context, children);
        m_opens.set(context, opens);
        setRoots(context, roots);
    }
    [[nodiscard]] Constant roots() const
    {
        return m_roots.get();
    }
    void setRoots(NativeContext& context, const Constant& roots)
    {
        const Busy busy(*this);
        m_roots.set(context, roots);
        setSource(m_root, roots);
    }

    [[nodiscard]] std::size_t count() const override
    {
        return m_rows.size();
    }
    [[nodiscard]] Constant at(std::size_t index) const override
    {
        return m_rows[index]->value.get();
    }
    [[nodiscard]] TreeLevels* levels() override
    {
        return this;
    }
    void trace(core::common::Tracer& tracer) const override
    {
        ModelData::trace(tracer);
        tracer(m_roots);
        tracer(m_childrenOf);
        tracer(m_opens);
        std::vector<const Node*> nodes{&m_root};

        while (!nodes.empty()) {
            const Node& node = *nodes.back();
            nodes.pop_back();
            tracer(node.value);

            if (node.following != nullptr) {
                tracer(node.following->source);
            }

            for (const auto& child : node.children) {
                nodes.push_back(child.get());
            }
        }
    }
    void refresh() override
    {
        // Every read comes here: nothing to look at while nothing waits in the graph.
        if (m_following.empty() || !module().graph().hasPendingBindings()) {
            return;
        }

        const Busy busy(*this);
        std::vector<Node*> nodes;
        nodes.reserve(m_following.size());

        for (const Following* following : m_following) {
            nodes.push_back(following->node);
        }

        for (Node* node : nodes) {
            if (!node->dead && node->following != nullptr && node->following->model != nullptr) {
                node->following->model->refresh();
            }

            if (!node->dead && node->following != nullptr) {
                module().graph().refresh(node->following->effect);
            }
        }
    }

    // The levels.

    [[nodiscard]] std::size_t depth(std::size_t index) const override
    {
        return m_rows[index]->depth;
    }
    [[nodiscard]] bool isExpanded(std::size_t index) const override
    {
        return m_rows[index]->expanded && !m_rows[index]->children.empty();
    }
    [[nodiscard]] bool hasChildren(std::size_t index) override
    {
        const Busy busy(*this);
        Node& node = *m_rows[index];

        if (!node.loaded) {
            if (isNone(m_opens.get())) {
                load(node);
            }
            else if (!node.asked) {
                follow(node);
            }
        }

        const bool opens = opensNow(node);
        node.told = opens;
        return opens;
    }
    [[nodiscard]] std::size_t parentOf(std::size_t index) const override
    {
        const Node* parent = m_rows[index]->parent;

        if (parent == &m_root) {
            return NoIndex;
        }

        while (m_rows[index] != parent) {
            --index;
        }

        return index;
    }
    void setExpanded(std::size_t index, bool expanded) override
    {
        const Busy busy(*this);
        Node& node = *m_rows[index];

        if (expanded) {
            expand(node);
        }
        else {
            collapse(node);
        }
    }

    // Every element down to a depth, which is then the one of the last ones shown.
    void expandAll(std::size_t levels)
    {
        const Busy busy(*this);
        std::vector<Node*> opened;
        std::vector<Node*> nodes = nodesOf(m_root);

        while (!nodes.empty()) {
            Node& node = *nodes.back();
            nodes.pop_back();

            if (node.dead || node.depth >= levels) {
                continue;
            }

            if (!isUpToDate(node)) {
                load(node);
            }

            opened.push_back(&node);
            const auto inside = nodesOf(node);
            nodes.insert(nodes.end(), inside.begin(), inside.end());
        }

        for (Node* node : opened) {
            node->expanded = node->expanded || (!node->dead && !node->children.empty());
        }

        rebuild(false);
    }
    void collapseAll()
    {
        const Busy busy(*this);
        m_leftOpen.clear();
        std::vector<Node*> nodes = nodesOf(m_root);

        while (!nodes.empty()) {
            Node& node = *nodes.back();
            nodes.pop_back();
            node.expanded = false;
            node.fresh = false;
            const auto inside = nodesOf(node);
            nodes.insert(nodes.end(), inside.begin(), inside.end());
        }

        rebuild(true);
    }
    // The first element that is the value, from the top, with those it is in open; NoIndex when there is none. through:
    // whether an element may have it inside (none: any).
    std::size_t reveal(const Constant& value, const Constant& through)
    {
        const Busy busy(*this);
        std::vector<Node*> nodes = nodesOf(m_root);

        while (!nodes.empty()) {
            Node& node = *nodes.back();
            nodes.pop_back();

            if (node.dead) {
                continue;
            }

            if (sameValue(node.value.get(), value)) {
                for (Node* around = node.parent; around != &m_root; around = around->parent) {
                    around->expanded = true;
                }

                rebuild(false);
                return node.dead ? NoIndex : rowOf(node);
            }

            if (!isNone(through)) {
                const auto may = call(through, node.value.get());

                if (!may || !asBool(*may) || node.dead) {
                    continue;
                }
            }

            if (!node.loaded) {
                load(node);
            }

            const auto inside = nodesOf(node);
            nodes.insert(nodes.end(), inside.begin(), inside.end());
        }

        return NoIndex;
    }
    // The element changed inside.
    void touch(std::size_t index)
    {
        const Busy busy(*this);
        askAgain(*m_rows[index]);
        updated(*m_rows[index]);
    }
    // Everything is asked again.
    void askEverything()
    {
        const Busy busy(*this);
        setSource(m_root, m_roots.get());
        std::vector<Node*> nodes = nodesOf(m_root);

        while (!nodes.empty()) {
            Node& node = *nodes.back();
            nodes.pop_back();

            if (!node.dead) {
                askAgain(node);
                const auto inside = nodesOf(node);
                nodes.insert(nodes.end(), inside.begin(), inside.end());
            }
        }

        if (!m_rows.empty()) {
            notify({ModelChange::Kind::Updated, 0, m_rows.size()});
        }
    }

private:
    struct Following;

    // An element met so far.
    struct Node
    {
        TracedValue value;
        Node* parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;
        // How its children are followed, when they are.
        std::unique_ptr<Following> following;
        std::size_t depth = 0;
        // Its row, while the rows are made again (rebuild()).
        std::size_t place = NoIndex;
        // Its children were asked (else `children` is empty); since it was last closed.
        bool loaded = false;
        bool fresh = false;
        // The user or the program opened it: its children are shown when it is.
        bool expanded = false;
        // The function that says whether there is something inside was called, and what it said.
        bool asked = false;
        bool opens = false;
        // What the last one who asked was told (hasChildren()).
        std::optional<bool> told;
        // It left the tree.
        bool dead = false;
    };
    struct Following
    {
        Node* node = nullptr;
        std::size_t index = 0;
        // The model of its children.
        TracedValue source;
        std::shared_ptr<ModelData> model;
        Signal<const ModelChange&>::Connection connection = 0;
        // Runs the function again when what it read changes.
        Effect effect;
    };
    using ValueAt = std::function<Constant(std::size_t)>;

    // The code of the program that runs in an operation may take away what the operation is about: the model lives until
    // the outermost one ends, and so do the nodes that leave it.
    class Busy
    {
    public:
        explicit Busy(TreeData& tree) : m_tree(tree), m_keep(tree.shared_from_this())
        {
            if (m_tree.m_busy++ == 0) {
                m_tree.m_failed = false;
            }
        }
        ~Busy()
        {
            if (--m_tree.m_busy == 0) {
                m_tree.m_graveyard.clear();
            }
        }
        Busy(const Busy&) = delete;
        Busy& operator=(const Busy&) = delete;

    private:
        TreeData& m_tree;
        std::shared_ptr<ScriptObject> m_keep;
    };

    // The children of a node, the last one first (the first one is at the end of a stack).
    [[nodiscard]] static std::vector<Node*> nodesOf(const Node& node)
    {
        std::vector<Node*> nodes;
        nodes.reserve(node.children.size());

        for (auto child = node.children.rbegin(); child != node.children.rend(); ++child) {
            nodes.push_back(child->get());
        }

        return nodes;
    }

    // What there is inside a node.

    [[nodiscard]] static bool opensNow(const Node& node)
    {
        return node.loaded ? !node.children.empty() : node.asked && node.opens;
    }
    // Its children are those of now: asked since it was opened, or followed.
    [[nodiscard]] static bool isUpToDate(const Node& node)
    {
        return node.loaded && (node.fresh || node.following != nullptr);
    }
    void load(Node& node)
    {
        node.loaded = true;
        node.fresh = true;
        follow(node);
    }
    void askAgain(Node& node)
    {
        if (node.loaded) {
            load(node);
        }
        else {
            unfollow(node);
            node.asked = false;
            node.told.reset();
        }
    }
    // Runs the function of the program for the node, and again when what it read changes.
    void follow(Node& node)
    {
        if (node.following != nullptr) {
            node.following->effect.reset();
        }

        Effect effect;
        module().graph().untracked(
            [&] { module().graph().structure(effect, [this, asked = &node] { evaluate(*asked); }); });
        if (!node.dead && effect.hasDependencies()) {
            following(node).effect = std::move(effect);
        }
        else if (node.following != nullptr && node.following->model == nullptr) {
            unfollow(node);
        }
    }
    void evaluate(Node& node)
    {
        if (node.dead) {
            return;
        }

        const Busy busy(*this);
        const auto result = call(node.loaded ? m_childrenOf.get() : m_opens.get(), node.value.get());

        if (node.dead) {
            return;
        }

        module().graph().untracked([&] {
            if (node.loaded) {
                setSource(node, result.value_or(none()));
            }
            else {
                node.asked = true;
                node.opens = result && asBool(*result);
                noteOpens(node, false);
            }
        });
    }
    Following& following(Node& node)
    {
        if (node.following == nullptr) {
            node.following = std::make_unique<Following>();
            node.following->node = &node;
            node.following->index = m_following.size();
            m_following.push_back(node.following.get());
        }

        return *node.following;
    }
    void forgetModel(Node& node)
    {
        if (node.following != nullptr && node.following->model != nullptr) {
            node.following->model->elementsChanged.disconnect(node.following->connection);
            node.following->model = nullptr;
            node.following->source.reset();
        }
    }
    void unfollow(Node& node)
    {
        if (node.following == nullptr) {
            return;
        }

        forgetModel(node);
        const std::size_t index = node.following->index;
        m_following[index] = m_following.back();
        m_following[index]->index = index;
        m_following.pop_back();
        node.following = nullptr;
    }
    // The result of a function for an element; nullopt after an error (reported).
    [[nodiscard]] std::optional<Constant> call(const Constant& function, const Constant& value)
    {
        embed::Vm* vm = module().vm();

        if (vm == nullptr || isNone(function) || m_failed) {
            return std::nullopt;
        }

        const Work work(module(), WorkKind::Binding, function);
        auto result = vm->invokeConstant(function, std::span<const Constant>(&value, 1));

        if (!result.ok()) {
            // Once: the next elements would say the same.
            m_failed = true;
            module().reportError(result.error());
            return std::nullopt;
        }

        return result.value();
    }

    // The children of a node are the elements of a list or of a model (none: nothing).
    void setSource(Node& node, const Constant& elements)
    {
        const auto model = isNone(elements) ? nullptr : modelOf(module(), elements);

        if (model == nullptr) {
            forgetModel(node);
            compare(node, isNone(elements) ? std::vector<Constant>{} : asList(elements));
            return;
        }

        Following& follows = following(node);

        if (follows.model != model) {
            forgetModel(node);
            follows.source.set(module().vm()->machine(), elements);
            follows.model = model;
            follows.connection = model->elementsChanged.connect(
                [this, changed = &node](const ModelChange& change) { sourceChanged(*changed, change); });
        }

        model->refresh();

        if (!node.dead) {
            compareWithModel(node);
        }
    }
    void compareWithModel(Node& node)
    {
        const auto model = node.following->model;
        std::vector<Constant> values;
        values.reserve(model->count());

        for (std::size_t index = 0; index < model->count(); ++index) {
            values.push_back(model->at(index));
        }

        compare(node, values);
    }
    void compare(Node& node, const std::vector<Constant>& values)
    {
        std::vector<Constant> before;
        before.reserve(node.children.size());

        for (const auto& child : node.children) {
            before.push_back(child->value.get());
        }

        std::vector<std::size_t> order;

        if (const auto change = changeBetween(before, values, order)) {
            apply(node, *change, values.size(), [&values](std::size_t index) { return values[index]; });
        }
    }
    void sourceChanged(Node& node, const ModelChange& change)
    {
        if (node.dead) {
            return;
        }

        const Busy busy(*this);
        module().graph().untracked([&] {
            const auto model = node.following->model;
            const std::size_t had = node.children.size();
            const std::size_t now = change.kind == ModelChange::Kind::Inserted  ? had + change.count
                                    : change.kind == ModelChange::Kind::Removed ? had - std::min(change.count, had)
                                                                                : had;
            const bool remapped = change.kind == ModelChange::Kind::Remapped;

            if (change.kind == ModelChange::Kind::Reset || (remapped && change.order->size() != had) ||
                (!remapped && now != model->count())) {
                // Told late (another one who was told changed the model again): what it has now.
                compareWithModel(node);
                return;
            }

            apply(node, change, model->count(), [&model](std::size_t index) { return model->at(index); });
        });
    }

    // The changes of the children of a node; its rows, when they are shown, change with them.
    void apply(Node& node, const ModelChange& change, std::size_t count, const ValueAt& valueAt)
    {
        const bool shown = isOpen(node);
        bool told = false;
        const auto tell = [&](const ModelChange& rows) {
            told = true;
            notify(rows);
        };
        auto& children = node.children;
        const auto child = [&children](std::size_t index) {
            return children.begin() + std::ptrdiff_t(index);
        };
        const auto row = [this](std::size_t index) {
            return m_rows.begin() + std::ptrdiff_t(index);
        };

        switch (change.kind) {
            case ModelChange::Kind::Inserted: {
                const std::size_t place = shown ? rowOfChild(node, change.index) : 0;
                std::vector<std::unique_ptr<Node>> added;
                std::vector<Node*> rows;
                added.reserve(change.count);
                rows.reserve(shown ? change.count : 0);

                for (std::size_t index = 0; index < change.count; ++index) {
                    added.push_back(make(node, valueAt(change.index + index)));

                    if (shown) {
                        rows.push_back(added.back().get());
                    }
                }

                children.insert(
                    child(change.index), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
                if (shown) {
                    m_rows.insert(row(place), rows.begin(), rows.end());
                    tell({ModelChange::Kind::Inserted, place, change.count});
                }

                break;
            }
            case ModelChange::Kind::Removed: {
                const std::size_t begin = shown ? rowOfChild(node, change.index) : 0;
                const std::size_t end = shown ? rowOfChild(node, change.index + change.count) : 0;

                for (std::size_t index = change.index; index < change.index + change.count; ++index) {
                    bury(std::move(children[index]));
                }

                children.erase(child(change.index), child(change.index + change.count));

                if (shown) {
                    m_rows.erase(row(begin), row(end));
                    tell({ModelChange::Kind::Removed, begin, end - begin});
                }

                break;
            }
            case ModelChange::Kind::Moved: {
                const std::size_t begin = shown ? rowOfChild(node, change.index) : 0;
                const std::size_t end = shown ? rowOfChild(node, change.index + change.count) : 0;
                const std::vector<Node*> rows(row(begin), row(end));
                m_rows.erase(row(begin), row(end));
                std::vector<std::unique_ptr<Node>> moved(std::make_move_iterator(child(change.index)),
                                                         std::make_move_iterator(child(change.index + change.count)));
                children.erase(child(change.index), child(change.index + change.count));
                const std::size_t to = shown ? rowOfChild(node, change.to) : 0;
                children.insert(
                    child(change.to), std::make_move_iterator(moved.begin()), std::make_move_iterator(moved.end()));
                m_rows.insert(row(to), rows.begin(), rows.end());

                if (shown && to != begin) {
                    tell({ModelChange::Kind::Moved, begin, end - begin, to});
                }

                break;
            }
            case ModelChange::Kind::Updated: {
                std::vector<Node*> changed;

                for (std::size_t index = change.index; index < change.index + change.count; ++index) {
                    children[index]->value.set(module().vm()->machine(), valueAt(index));
                    changed.push_back(children[index].get());
                }

                for (Node* updatedNode : changed) {
                    if (!updatedNode->dead) {
                        askAgain(*updatedNode);
                    }

                    if (!updatedNode->dead) {
                        updated(*updatedNode);
                    }
                }

                break;
            }
            case ModelChange::Kind::Remapped:
            case ModelChange::Kind::Reset: {
                std::vector<std::unique_ptr<Node>> now(count);

                for (std::size_t index = 0; index < children.size(); ++index) {
                    const std::size_t place =
                        change.kind == ModelChange::Kind::Remapped ? (*change.order)[index] : NoIndex;
                    if (place != NoIndex) {
                        now[place] = std::move(children[index]);
                    }
                    else {
                        bury(std::move(children[index]));
                    }
                }

                for (std::size_t index = 0; index < count; ++index) {
                    if (now[index] == nullptr) {
                        now[index] = make(node, valueAt(index));
                    }
                }

                children = std::move(now);

                if (!shown) {
                    break;
                }

                told = true;

                if (&node == &m_root && change.kind == ModelChange::Kind::Reset) {
                    m_rows.clear();
                    addRows(m_root, m_rows);
                    notify({});
                }
                else {
                    rebuild(false);
                }

                break;
            }
        }

        noteOpens(node, told);
        openAgain();
    }
    [[nodiscard]] std::unique_ptr<Node> make(Node& parent, const Constant& value)
    {
        auto node = std::make_unique<Node>();
        node->value.set(module().vm()->machine(), value);
        node->parent = &parent;
        node->depth = parent.depth + 1;

        if (!m_leftOpen.empty() && wasOpen(value)) {
            m_opensAgain.push_back(node.get());
        }

        return node;
    }
    // An element that left the tree while it was open comes back (what was searched is no longer, it was moved in another
    // one): it opens.
    [[nodiscard]] bool wasOpen(const Constant& value)
    {
        const auto [from, to] = m_leftOpen.equal_range(hashOf(value));
        const auto found =
            std::find_if(from, to, [&value](const auto& left) { return sameValue(left.second.get(), value); });
        if (found == to) {
            return false;
        }

        m_leftOpen.erase(found);
        return true;
    }
    void openAgain()
    {
        if (m_opening || m_opensAgain.empty()) {
            return;
        }

        // The children of one may be others: all of them, then their rows in one change.
        m_opening = true;

        for (std::size_t index = 0; index < m_opensAgain.size(); ++index) {
            if (Node& node = *m_opensAgain[index]; !node.dead && !node.loaded) {
                load(node);
            }
        }

        for (Node* node : m_opensAgain) {
            node->expanded = !node->dead;
        }

        m_opensAgain.clear();
        m_opening = false;
        rebuild(false);
    }
    void rememberOpen(const Node& node)
    {
        const Constant& value = node.value.get();

        if (isNone(value) || module().vm() == nullptr) {
            return;
        }

        // Without those that are no more.
        if (m_leftOpen.size() >= m_leftOpenLimit) {
            std::erase_if(m_leftOpen, [](const auto& left) { return left.second.empty(); });
            m_leftOpenLimit = std::max<std::size_t>(64, 2 * m_leftOpen.size());
        }

        m_leftOpen.emplace(hashOf(value), WeakValue(module().vm()->machine(), value));
    }
    // A node leaves the tree with those inside it (not one in the other: a branch may be very deep).
    void bury(std::unique_ptr<Node> gone)
    {
        std::size_t next = m_graveyard.size();
        m_graveyard.push_back(std::move(gone));

        for (; next < m_graveyard.size(); ++next) {
            Node& node = *m_graveyard[next];
            node.dead = true;

            if (node.expanded) {
                rememberOpen(node);
            }

            unfollow(node);
            auto children = std::exchange(node.children, {});
            m_graveyard.insert(
                m_graveyard.end(), std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
        }
    }

    // The rows.

    // Its children are rows: it is open, and so is what it is in.
    [[nodiscard]] bool isOpen(const Node& node) const
    {
        const Node* around = &node;

        while (around != &m_root && around->expanded) {
            around = around->parent;
        }

        return around == &m_root;
    }
    [[nodiscard]] bool isRow(const Node& node) const
    {
        return !node.dead && &node != &m_root && isOpen(*node.parent);
    }
    [[nodiscard]] std::size_t rowOf(const Node& node) const
    {
        const auto found = std::find(m_rows.begin(), m_rows.end(), &node);
        return found != m_rows.end() ? std::size_t(found - m_rows.begin()) : NoIndex;
    }
    // Of a node that is a row: the one after what it has inside it.
    [[nodiscard]] std::size_t rowAfter(const Node& node) const
    {
        std::size_t row = rowOf(node) + 1;

        while (row < m_rows.size() && m_rows[row]->depth > node.depth) {
            ++row;
        }

        return row;
    }
    // Where the child at the index is, or would be, in an open node.
    [[nodiscard]] std::size_t rowOfChild(const Node& node, std::size_t index) const
    {
        if (index < node.children.size()) {
            return rowOf(*node.children[index]);
        }

        return &node == &m_root ? m_rows.size() : rowAfter(node);
    }
    // The rows inside a node, in order.
    static void addRows(const Node& node, std::vector<Node*>& rows)
    {
        std::vector<Node*> nodes = nodesOf(node);

        while (!nodes.empty()) {
            Node* next = nodes.back();
            nodes.pop_back();
            rows.push_back(next);

            if (next->expanded) {
                const auto inside = nodesOf(*next);
                nodes.insert(nodes.end(), inside.begin(), inside.end());
            }
        }
    }
    // The rows from nothing: where the ones there were are is told in one change (folded: nodes were closed).
    void rebuild(bool folded)
    {
        const std::vector<Node*> before = std::exchange(m_rows, {});
        m_rows.reserve(before.size());
        addRows(m_root, m_rows);

        for (Node* node : before) {
            node->place = NoIndex;
        }

        for (std::size_t row = 0; row < m_rows.size(); ++row) {
            m_rows[row]->place = row;
        }

        std::vector<std::size_t> order;
        order.reserve(before.size());

        for (const Node* node : before) {
            order.push_back(node->dead ? NoIndex : node->place);
        }

        if (auto change = changeOfOrder(order, m_rows.size())) {
            change->folded = folded;
            notify(*change);
        }
    }
    void updated(Node& node)
    {
        if (isRow(node)) {
            notify({ModelChange::Kind::Updated, rowOf(node), 1});
        }
    }
    // Whether there is something in the node may have changed: told when no other change was.
    void noteOpens(Node& node, bool told)
    {
        if (&node == &m_root || node.dead || !node.told || *node.told == opensNow(node)) {
            return;
        }

        node.told = opensNow(node);

        if (!told) {
            updated(node);
        }
    }

    void expand(Node& node)
    {
        if (!isUpToDate(node)) {
            load(node);
            // Where something was expected there may be nothing.
            noteOpens(node, false);
        }

        if (node.dead || (node.expanded && !node.children.empty())) {
            return;
        }

        if (node.children.empty()) {
            // What it has may come later: it opens then, if the program says that there is something.
            const auto opens = isNone(m_opens.get()) ? std::nullopt : call(m_opens.get(), node.value.get());
            node.expanded = node.expanded || (opens && asBool(*opens));
            return;
        }

        node.expanded = true;

        if (isOpen(node)) {
            std::vector<Node*> rows;
            addRows(node, rows);
            const std::size_t place = rowOf(node) + 1;
            m_rows.insert(m_rows.begin() + std::ptrdiff_t(place), rows.begin(), rows.end());
            notify({ModelChange::Kind::Inserted, place, rows.size()});
        }
    }
    void collapse(Node& node)
    {
        if (!node.expanded) {
            return;
        }

        const bool shown = isOpen(node);
        const std::size_t begin = shown ? rowOf(node) + 1 : 0;
        const std::size_t end = shown ? rowAfter(node) : 0;
        node.expanded = false;
        node.fresh = false;

        if (begin < end) {
            m_rows.erase(m_rows.begin() + std::ptrdiff_t(begin), m_rows.begin() + std::ptrdiff_t(end));
            ModelChange change{ModelChange::Kind::Removed, begin, end - begin};
            change.folded = true;
            notify(change);
        }
    }

    TracedValue m_roots;
    // `(T) -> list<T> | ui::Model<T>`, and `(T) -> bool` or none.
    TracedValue m_childrenOf;
    TracedValue m_opens;
    Node m_root;
    // The nodes shown.
    std::vector<Node*> m_rows;
    std::vector<Following*> m_following;
    std::vector<std::unique_ptr<Node>> m_graveyard;
    // The elements that left the tree while they were open, by the hash of their value.
    std::unordered_multimap<std::size_t, WeakValue> m_leftOpen;
    std::size_t m_leftOpenLimit = 64;
    // Nodes that open as they were, once they are in their places.
    std::vector<Node*> m_opensAgain;
    bool m_opening = false;
    int m_busy = 0;
    // A function had a runtime error in this operation.
    bool m_failed = false;
};

TreeData& treeOf(const Constant& value)
{
    return static_cast<TreeData&>(*hostData<ScriptObject>(value));
}

} // namespace

void addTreeModel(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("TreeModel");
    classes.treeModel = &klass;
    const auto t = Type::typeParameter("T", "T");
    const Type elements = Type::unionOf({Type::list(t), classes.model->type().withTypeArguments({t})});
    const auto test = fn({t}, BOOL);
    klass.typeParameters({t});
    klass.base(*classes.model, {t});
    klass.trace([](const void* data, core::common::Tracer& tracer) {
        static_cast<const ModelData&>(*static_cast<const ScriptObject*>(data)).trace(tracer);
    });
    klass.constructor({elements, fn({t}, elements), optional(test)},
                      [&module, &klass](NativeContext& context, Args args) {
                          auto data = std::make_shared<TreeData>(module);
                          const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
                          // Alive while its functions run, which may start a collection.
                          const auto pinned = embed::Value::fromConstant(*module.vm(), instance, klass.type());
                          module.graph().untracked([&] { data->start(context, args[0], args[1], args[2]); });
                          return instance;
                      },
                      {"roots", "children", {"hasChildren", Variant()}});
    ObjectClass treeClass(module, classes, klass, nullptr);
    treeClass.property<TreeData>(
        "roots",
        &ModelData::rootsKey,
        elements,
        [](NativeContext&, TreeData& data) { return data.roots(); },
        [&module](NativeContext& context, TreeData& data, const Constant& value) {
            data.propertyChanged(ModelData::rootsKey);
            module.graph().untracked([&] { data.setRoots(context, value); });
        },
        "The elements at the top. Others may be given: those that are in both stay as they are, open or closed.",
        false);

    // The questions about a row, which a binding follows: also the one of a row that is going, whose index may be of no
    // element any more (it is given what `otherwise` says).
    const auto ask = [&module, &klass](const char* name, const Type& result, const Constant& otherwise, auto answer) {
        klass.method(name,
                     fn({INT}, result),
                     [&module, answer, otherwise](NativeContext&, Args args) {
                         TreeData& data = treeOf(args[0]);
                         data.refresh();
                         const std::int64_t index = asInt(args[1]);
                         const bool known = index >= 0 && std::uint64_t(index) < data.count();
                         const Constant value =
                             known ? module.graph().untracked([&] { return answer(data, std::size_t(index)); })
                                   : otherwise;
                         track(module, data, ModelData::itemsKey);
                         return value;
                     },
                     {"index"});
    };
    ask("depth", INT, integer(0), [](TreeData& data, std::size_t index) {
        return integer(std::int64_t(data.depth(index)));
    });
    ask("isExpanded", BOOL, boolean(false), [](TreeData& data, std::size_t index) {
        return boolean(data.isExpanded(index));
    });
    ask("hasChildren", BOOL, boolean(false), [](TreeData& data, std::size_t index) {
        return boolean(data.hasChildren(index));
    });
    ask("parentIndex", INT, integer(-1), [](TreeData& data, std::size_t index) {
        const std::size_t parent = data.parentOf(index);
        return integer(parent == NoIndex ? -1 : std::int64_t(parent));
    });
    const auto act = [&module, &klass](const char* name, auto action) {
        klass.method(name,
                     fn({INT}, NONE),
                     [&module, action](NativeContext&, Args args) {
                         TreeData& data = treeOf(args[0]);
                         const std::size_t index = modelIndex(args[1], data.count());
                         module.graph().untracked([&] { action(data, index); });
                         return none();
                     },
                     {"index"});
    };
    act("expand", [](TreeData& data, std::size_t index) { data.setExpanded(index, true); });
    act("collapse", [](TreeData& data, std::size_t index) { data.setExpanded(index, false); });
    act("toggle", [](TreeData& data, std::size_t index) { data.setExpanded(index, !data.isExpanded(index)); });
    act("touch", [](TreeData& data, std::size_t index) { data.touch(index); });
    klass
        .method("expandAll",
                fn({optional(INT)}, NONE),
                [&module](NativeContext&, Args args) {
                    const std::size_t levels =
                        isNone(args[1]) ? NoIndex : std::size_t(std::max<std::int64_t>(asInt(args[1]), 0));
                    module.graph().untracked([&] { treeOf(args[0]).expandAll(levels); });
                    return none();
                },
                {{"levels", Variant()}})
        .method("collapseAll",
                fn({}, NONE),
                [&module](NativeContext&, Args args) {
                    module.graph().untracked([&] { treeOf(args[0]).collapseAll(); });
                    return none();
                })
        .method("reveal",
                fn({t, optional(test)}, INT),
                [&module](NativeContext&, Args args) {
                    const std::size_t index =
                        module.graph().untracked([&] { return treeOf(args[0]).reveal(args[1], args[2]); });
                    return integer(index == NoIndex ? -1 : std::int64_t(index));
                },
                {"value", {"through", Variant()}})
        .method("refresh", fn({}, NONE), [&module](NativeContext&, Args args) {
            module.graph().untracked([&] { treeOf(args[0]).askEverything(); });
            return none();
        });
    klass.document(
        {},
        "The elements of a tree that are shown, for a `ui::TreeView` or a `ui::TableView`: the ones at the top, and under "
        "each open one those inside it. Its indexes are those of the rows. What was open in a closed one is open again with "
        "it.");
    klass.document(
        "init",
        "A tree with the elements at the top and the function that gives those inside one, a list or a model "
        "(`ui::TreeModel(folders, (folder) => folder.files)`). It is called when an element is opened and for each one in "
        "sight, to know whether it has an arrow; with `hasChildren`, which says that, only when it is opened. A model is "
        "followed, and so are the properties that the functions read.");
    klass.document("depth", "How many elements the one at the index is in, 0 at the top.");
    klass.document(
        "isExpanded",
        "The element is open: the ones inside it are the next rows. False for an index of no element, as the other questions: a "
        "row that goes may still ask.");
    klass.document("hasChildren", "There are elements inside it.");
    klass.document("parentIndex", "The index of the element it is in, -1 at the top.");
    klass.document("expand", "Opens the element; nothing when there is nothing inside it.");
    klass.document("collapse", "Closes the element.");
    klass.document("toggle", "Opens the element, or closes it when it is open.");
    klass.document(
        "touch",
        "The element changed inside (a field, which no binding follows): what shows it is computed again, and "
        "what is inside it is asked again.");
    klass.document(
        "expandAll",
        "Opens every element, or those of the first levels (`expandAll(1)`: the ones at the top). The function is called "
        "for all of them: give the levels for a tree that has no end.");
    klass.document("collapseAll", "Closes every element: the rows are the ones at the top.");
    klass.document(
        "reveal",
        "Opens what the element is in and returns its index, -1 when the tree does not have it "
        "(`view.currentIndex = tree.reveal(file)`). It looks inside every element, or only in those that `through` says "
        "(`(folder) => path.startsWith(folder.path)`).");
    klass.document(
        "refresh",
        "Asks again what is inside every element known, after changes that nothing told: those that are still "
        "there stay as they are.");
}

} // namespace ikizama::gui::module
