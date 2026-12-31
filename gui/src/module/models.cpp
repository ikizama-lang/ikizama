#include "module/models.h"

#include "module/objectclass.h"

#include <ikizama/core/common/constant.h>

#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <utility>

namespace ikizama::gui::module {

using core::common::TracedValue;

namespace {

// More changes than this are told as one (ModelChange::Kind::Remapped).
constexpr std::size_t FewChanges = 16;

[[noreturn]] void outOfRange(std::int64_t index, std::size_t count)
{
    throw NativeError("E0509",
                      "index " + std::to_string(index) + " out of range for a model of " + std::to_string(count) +
                          (count == 1 ? " element" : " elements"));
}

ModelData& dataOf(const Constant& value)
{
    return static_cast<ModelData&>(*hostData<ScriptObject>(value));
}

} // namespace

std::size_t modelIndex(const Constant& value, std::size_t count)
{
    const std::int64_t index = asInt(value);

    if (index < 0 || std::uint64_t(index) >= count) {
        outOfRange(index, count);
    }

    return std::size_t(index);
}

// ModelData.

void ModelData::trace(core::common::Tracer& tracer) const
{
    reactions.trace(tracer);
}

void ModelData::notify(const ModelChange& change)
{
    // A handler of the views or of the graph may drop the last reference to it.
    const auto keep = shared_from_this();
    propertyChanged(itemsKey);

    if (change.kind != ModelChange::Kind::Moved && change.kind != ModelChange::Kind::Updated) {
        propertyChanged(countKey);
    }

    elementsChanged.emit(change);
}

std::shared_ptr<ModelData> modelOf(const UiModule& module, const Constant& value)
{
    const auto* instance = core::common::hostInstanceOf(value);

    if (instance == nullptr || !instance->klass()->isOrDerivesFrom(module.classes().model->qualifiedName())) {
        return nullptr;
    }

    return std::static_pointer_cast<ModelData>(hostData<ScriptObject>(value)->shared_from_this());
}

// The elements of two lists.

std::size_t hashOf(const Constant& value)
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

std::optional<ModelChange> changeBetween(const std::vector<Constant>& before,
                                         const std::vector<Constant>& after,
                                         std::vector<std::size_t>& order)
{
    const std::size_t shorter = std::min(before.size(), after.size());
    std::size_t prefix = 0;

    while (prefix < shorter && sameValue(before[prefix], after[prefix])) {
        ++prefix;
    }

    std::size_t suffix = 0;

    while (suffix < shorter - prefix &&
           sameValue(before[before.size() - 1 - suffix], after[after.size() - 1 - suffix])) {
        ++suffix;
    }

    const std::size_t gone = before.size() - prefix - suffix;
    const std::size_t come = after.size() - prefix - suffix;

    if (gone == 0 && come == 0) {
        return std::nullopt;
    }

    if (gone == 0) {
        return ModelChange{ModelChange::Kind::Inserted, prefix, come};
    }

    if (come == 0) {
        return ModelChange{ModelChange::Kind::Removed, prefix, gone};
    }

    // Between them: each old element is the first new one of the same value not taken yet.
    std::unordered_multimap<std::size_t, std::size_t> byHash;
    byHash.reserve(come);

    for (std::size_t index = come; index-- > 0;) {
        byHash.emplace(hashOf(after[prefix + index]), prefix + index);
    }

    order.assign(before.size(), NoIndex);
    std::size_t found = 0;

    for (std::size_t index = 0; index < before.size(); ++index) {
        if (index < prefix) {
            order[index] = index;
            continue;
        }

        if (index >= before.size() - suffix) {
            order[index] = index + after.size() - before.size();
            continue;
        }

        const auto [from, to] = byHash.equal_range(hashOf(before[index]));
        auto chosen = to;

        for (auto entry = from; entry != to; ++entry) {
            if ((chosen == to || entry->second < chosen->second) && sameValue(after[entry->second], before[index])) {
                chosen = entry;
            }
        }

        if (chosen != to) {
            order[index] = chosen->second;
            byHash.erase(chosen);
            ++found;
        }
    }

    if (found == 0) {
        // Other values in the same places; nothing in common: another list.
        if (gone == come && (prefix > 0 || suffix > 0 || gone == 1)) {
            return ModelChange{ModelChange::Kind::Updated, prefix, gone};
        }

        if (prefix == 0 && suffix == 0) {
            return ModelChange{};
        }
    }

    return ModelChange{ModelChange::Kind::Remapped, 0, after.size(), 0, &order};
}

Constant ListValues::at(std::size_t index) const
{
    const Constant values = m_values.get();
    // Emptied by the collector: its view goes too.
    return isNone(values) || index >= asList(values).size() ? none() : asList(values)[index];
}

void ListValues::set(NativeContext& context, const std::vector<Constant>& values)
{
    static const std::vector<Constant> Empty;
    const Constant old = m_values.get();
    std::vector<std::size_t> order;
    const auto change = changeBetween(isNone(old) ? Empty : asList(old), values, order);

    if (!change) {
        return;
    }

    m_values.set(context, context.makeList(values));
    m_count = values.size();
    elementsChanged.emit(*change);
}

// ui::ListModel<T>.

namespace {

class ListData final : public ModelData
{
public:
    using ModelData::ModelData;

    // U26: the rows that the user reorders in a view.
    bool moveElement(std::size_t from, std::size_t to) override
    {
        if (from >= count() || to >= count()) {
            return false;
        }

        move(from, to);
        return true;
    }

    [[nodiscard]] std::size_t count() const override
    {
        return m_values.size();
    }
    [[nodiscard]] Constant at(std::size_t index) const override
    {
        return m_values[index]->get();
    }
    void trace(core::common::Tracer& tracer) const override
    {
        ModelData::trace(tracer);

        for (const auto& value : m_values) {
            tracer(*value);
        }
    }

    void insert(NativeContext& context, std::size_t index, const std::vector<Constant>& values)
    {
        if (values.empty()) {
            return;
        }

        std::vector<std::unique_ptr<TracedValue>> added;
        added.reserve(values.size());

        for (const Constant& value : values) {
            added.push_back(std::make_unique<TracedValue>(context, value));
        }

        m_values.insert(m_values.begin() + std::ptrdiff_t(index),
                        std::make_move_iterator(added.begin()),
                        std::make_move_iterator(added.end()));
        notify({ModelChange::Kind::Inserted, index, values.size()});
    }
    void remove(std::size_t index, std::size_t count)
    {
        if (count == 0) {
            return;
        }

        const auto first = m_values.begin() + std::ptrdiff_t(index);
        m_values.erase(first, first + std::ptrdiff_t(count));
        notify({ModelChange::Kind::Removed, index, count});
    }
    void set(NativeContext& context, std::size_t index, const Constant& value)
    {
        if (!sameValue(m_values[index]->get(), value)) {
            m_values[index]->set(context, value);
            notify({ModelChange::Kind::Updated, index, 1});
        }
    }
    void touch(std::size_t index)
    {
        notify({ModelChange::Kind::Updated, index, 1});
    }
    void move(std::size_t from, std::size_t to)
    {
        if (from == to) {
            return;
        }

        auto value = std::move(m_values[from]);
        m_values.erase(m_values.begin() + std::ptrdiff_t(from));
        m_values.insert(m_values.begin() + std::ptrdiff_t(to), std::move(value));
        notify({ModelChange::Kind::Moved, from, 1, to});
    }
    // The elements that stay are the same rows.
    void replace(NativeContext& context, const std::vector<Constant>& values)
    {
        std::vector<Constant> old;
        old.reserve(m_values.size());

        for (const auto& value : m_values) {
            old.push_back(value->get());
        }

        std::vector<std::size_t> order;
        const auto change = changeBetween(old, values, order);

        if (!change) {
            return;
        }

        // The new values are alive: the arguments of the call are on the stack of the VM.
        m_values.resize(values.size());

        for (std::size_t index = 0; index < values.size(); ++index) {
            if (m_values[index] == nullptr) {
                m_values[index] = std::make_unique<TracedValue>();
            }

            m_values[index]->set(context, values[index]);
        }

        notify(*change);
    }
    // The elements at the indexes (sorted) go.
    void removeIndexes(const std::vector<std::size_t>& indexes)
    {
        if (indexes.empty()) {
            return;
        }

        if (indexes.back() - indexes.front() + 1 == indexes.size()) {
            remove(indexes.front(), indexes.size());
            return;
        }

        std::vector<std::size_t> order(m_values.size());
        std::vector<std::unique_ptr<TracedValue>> kept;
        kept.reserve(m_values.size() - indexes.size());
        std::size_t next = 0;

        for (std::size_t index = 0; index < m_values.size(); ++index) {
            if (next < indexes.size() && indexes[next] == index) {
                order[index] = NoIndex;
                ++next;
                continue;
            }

            order[index] = kept.size();
            kept.push_back(std::move(m_values[index]));
        }

        m_values = std::move(kept);
        notify({ModelChange::Kind::Remapped, 0, m_values.size(), 0, &order});
    }

private:
    std::vector<std::unique_ptr<TracedValue>> m_values;
};

// A model made from another one: the elements of the source it has, by their indexes there.
class DerivedData : public ModelData
{
public:
    DerivedData(UiModule& module, NativeContext& context, const Constant& source)
        : ModelData(module)
        , m_source(modelOf(module, source))
    {
        m_sourceValue.set(context, source);
        m_connection = m_source->elementsChanged.connect([this](const ModelChange& change) { sourceChanged(change); });
    }
    ~DerivedData() override
    {
        m_source->elementsChanged.disconnect(m_connection);
    }

    [[nodiscard]] std::size_t count() const override
    {
        return m_rows.size();
    }
    [[nodiscard]] Constant at(std::size_t index) const override
    {
        return m_source->at(m_rows[index]);
    }
    void trace(core::common::Tracer& tracer) const override
    {
        ModelData::trace(tracer);
        tracer(m_sourceValue);
        tracer(m_function);
    }
    void refresh() override
    {
        m_source->refresh();

        // The effects may go while one runs.
        for (std::size_t index = 0; index < m_effects.size(); ++index) {
            const std::size_t before = m_effects.size();
            module().graph().refresh(*m_effects[index]);

            if (m_effects.size() != before) {
                break;
            }
        }
    }
    // The function chooses the elements, or gives their keys.
    void setFunction(NativeContext& context, const Constant& function)
    {
        m_function.set(context, function);
        // What the old function read does not count any more.
        m_effects.clear();
        chooseAgain();
    }
    [[nodiscard]] Constant function() const
    {
        return m_function.get();
    }

protected:
    // The elements of the source, chosen and in order, from nothing (told by the caller).
    virtual std::vector<std::size_t> choose() = 0;
    virtual void sourceInserted(std::size_t index, std::size_t count) = 0;
    virtual void sourceUpdated(std::size_t index, std::size_t count) = 0;
    // The rows moved in the source or went: from the change, the rows still there with their new indexes, in order.
    virtual void sourceRemapped(const ModelChange& change) = 0;

    // Everything is chosen again; what is still there stays.
    void chooseAgain()
    {
        track([this] { take(choose()); });
    }
    // The rows become others: the views are told where the old ones are.
    void take(std::vector<std::size_t> rows)
    {
        if (rows == m_rows) {
            return;
        }

        std::vector<std::size_t> placeOf(m_source->count(), NoIndex);

        for (std::size_t place = 0; place < rows.size(); ++place) {
            placeOf[rows[place]] = place;
        }

        std::vector<std::size_t> order(m_rows.size(), NoIndex);

        for (std::size_t place = 0; place < m_rows.size(); ++place) {
            order[place] =
                m_rows[place] != NoIndex && m_rows[place] < placeOf.size() ? placeOf[m_rows[place]] : NoIndex;
        }

        tell(std::move(rows), order);
    }
    // The same, with the new place of each old row known (a row of m_rows that went from the source is NoIndex).
    void tell(std::vector<std::size_t> rows, const std::vector<std::size_t>& order)
    {
        m_rows = std::move(rows);

        if (const auto change = changeOfOrder(order, m_rows.size())) {
            notify(*change);
        }
    }

    // Runs the function, whose calls of the program are followed: when a property that they read changes, everything is
    // chosen again.
    void track(const std::function<void()>& function)
    {
        m_failed = false;
        // Too many followed apart (elements added one by one): all of them together.
        const bool again = m_effects.size() > std::max<std::size_t>(64, m_rows.size() / 16);

        if (again) {
            m_effects.clear();
        }

        m_effects.push_back(std::make_unique<Effect>());
        Effect* effect = m_effects.back().get();
        const auto run = [this, effect, function, again, first = true]() mutable {
            if (std::exchange(first, false)) {
                function();

                if (again) {
                    take(choose());
                }

                return;
            }

            // Its own effect follows everything from now on.
            std::erase_if(m_effects, [effect](const auto& other) { return other.get() != effect; });
            m_failed = false;
            take(choose());
        };
        const auto keep = shared_from_this();
        module().graph().structure(*effect, run);

        if (!m_effects.empty() && m_effects.back().get() == effect && !effect->hasDependencies()) {
            m_effects.pop_back();
        }
    }
    // The result of the function for an element of the source; nullopt after an error (reported).
    [[nodiscard]] std::optional<Constant> call(std::size_t index)
    {
        embed::Vm* vm = module().vm();
        const Constant function = m_function.get();

        if (vm == nullptr || isNone(function) || m_failed) {
            return std::nullopt;
        }

        const Constant value = m_source->at(index);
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

    std::shared_ptr<ModelData> m_source;
    std::vector<std::size_t> m_rows;

private:
    void sourceChanged(const ModelChange& change)
    {
        const auto keep = shared_from_this();
        module().graph().untracked([&] {
            switch (change.kind) {
                case ModelChange::Kind::Inserted:
                    track([&] { sourceInserted(change.index, change.count); });
                    break;
                case ModelChange::Kind::Updated:
                    track([&] { sourceUpdated(change.index, change.count); });
                    break;
                case ModelChange::Kind::Removed:
                case ModelChange::Kind::Moved:
                    sourceRemapped(change);
                    break;
                case ModelChange::Kind::Remapped:
                    track([&] { sourceRemapped(change); });
                    break;
                case ModelChange::Kind::Reset: {
                    m_rows.clear();
                    m_effects.clear();
                    track([&] { m_rows = choose(); });
                    notify({});
                    break;
                }
            }
        });
    }

    TracedValue m_sourceValue;
    TracedValue m_function;
    Signal<const ModelChange&>::Connection m_connection = 0;
    std::vector<std::unique_ptr<Effect>> m_effects;
    // The function had a runtime error in this run.
    bool m_failed = false;
};

// ui::FilteredModel<T>: its rows are in the order of the source.
class FilteredData final : public DerivedData
{
public:
    using DerivedData::DerivedData;

protected:
    std::vector<std::size_t> choose() override
    {
        return chosen(0, m_source->count());
    }
    void sourceInserted(std::size_t index, std::size_t count) override
    {
        const auto place = std::lower_bound(m_rows.begin(), m_rows.end(), index);
        const auto at = std::size_t(place - m_rows.begin());

        for (auto row = place; row != m_rows.end(); ++row) {
            *row += count;
        }

        const auto added = chosen(index, count);

        if (!added.empty()) {
            m_rows.insert(m_rows.begin() + std::ptrdiff_t(at), added.begin(), added.end());
            notify({ModelChange::Kind::Inserted, at, added.size()});
        }
    }
    void sourceUpdated(std::size_t index, std::size_t count) override
    {
        for (std::size_t row = index; row < index + count; ++row) {
            const auto place = std::lower_bound(m_rows.begin(), m_rows.end(), row);
            const auto at = std::size_t(place - m_rows.begin());
            const bool was = place != m_rows.end() && *place == row;
            const bool is = keeps(row);

            if (was && is) {
                notify({ModelChange::Kind::Updated, at, 1});
            }
            else if (was) {
                m_rows.erase(place);
                notify({ModelChange::Kind::Removed, at, 1});
            }
            else if (is) {
                m_rows.insert(place, row);
                notify({ModelChange::Kind::Inserted, at, 1});
            }
        }
    }
    void sourceRemapped(const ModelChange& change) override
    {
        // Where each row is now, then the new ones (of a source that was filtered or sorted again).
        std::vector<std::pair<std::size_t, std::size_t>> rows;
        rows.reserve(m_rows.size());

        for (std::size_t place = 0; place < m_rows.size(); ++place) {
            if (const std::size_t row = indexAfter(change, m_rows[place]); row != NoIndex) {
                rows.emplace_back(row, place);
            }
        }

        if (change.kind == ModelChange::Kind::Remapped) {
            std::vector<bool> old(m_source->count(), false);

            for (const std::size_t row : *change.order) {
                if (row != NoIndex) {
                    old[row] = true;
                }
            }

            for (std::size_t row = 0; row < old.size(); ++row) {
                if (!old[row] && keeps(row)) {
                    rows.emplace_back(row, NoIndex);
                }
            }
        }

        std::sort(rows.begin(), rows.end());
        std::vector<std::size_t> order(m_rows.size(), NoIndex);
        std::vector<std::size_t> now;
        now.reserve(rows.size());

        for (const auto& [row, place] : rows) {
            if (place != NoIndex) {
                order[place] = now.size();
            }

            now.push_back(row);
        }

        tell(std::move(now), order);
    }

private:
    [[nodiscard]] bool keeps(std::size_t index)
    {
        const auto result = call(index);
        return result && asBool(*result);
    }
    [[nodiscard]] std::vector<std::size_t> chosen(std::size_t index, std::size_t count)
    {
        std::vector<std::size_t> rows;

        for (std::size_t row = index; row < index + count; ++row) {
            if (keeps(row)) {
                rows.push_back(row);
            }
        }

        return rows;
    }
};

// ui::SortedModel<T>: all the rows of the source by a key, those of the same key in the order of the source.
class SortedData final : public DerivedData
{
public:
    using DerivedData::DerivedData;

    void trace(core::common::Tracer& tracer) const override
    {
        DerivedData::trace(tracer);

        for (const auto& key : m_keys) {
            if (key != nullptr) {
                tracer(*key);
            }
        }
    }
    [[nodiscard]] bool descending() const
    {
        return m_descending;
    }
    void setOrder(NativeContext& context, const Constant& key, bool descending)
    {
        if (descending != m_descending) {
            m_descending = descending;
            propertyChanged(descendingKey);
        }

        setFunction(context, key);
    }
    void setDescending(bool descending)
    {
        if (descending != m_descending) {
            m_descending = descending;
            propertyChanged(descendingKey);
            // The keys are the same.
            take(sorted());
        }
    }

protected:
    std::vector<std::size_t> choose() override
    {
        m_keys.clear();
        m_keys.resize(m_source->count());

        for (std::size_t index = 0; index < m_keys.size(); ++index) {
            computeKey(index);
        }

        return sorted();
    }
    void sourceInserted(std::size_t index, std::size_t count) override
    {
        for (std::size_t& row : m_rows) {
            row += row >= index ? count : 0;
        }

        std::vector<std::unique_ptr<TracedValue>> added(count);
        m_keys.insert(m_keys.begin() + std::ptrdiff_t(index),
                      std::make_move_iterator(added.begin()),
                      std::make_move_iterator(added.end()));
        for (std::size_t row = index; row < index + count; ++row) {
            computeKey(row);
        }

        if (count > FewChanges) {
            take(sorted());
            return;
        }

        for (std::size_t row = index; row < index + count; ++row) {
            const std::size_t place = placeOf(row);
            m_rows.insert(m_rows.begin() + std::ptrdiff_t(place), row);
            notify({ModelChange::Kind::Inserted, place, 1});
        }
    }
    void sourceUpdated(std::size_t index, std::size_t count) override
    {
        if (count > FewChanges) {
            for (std::size_t row = index; row < index + count; ++row) {
                computeKey(row);
            }

            take(sorted());

            for (std::size_t place = 0; place < m_rows.size(); ++place) {
                if (m_rows[place] >= index && m_rows[place] < index + count) {
                    notify({ModelChange::Kind::Updated, place, 1});
                }
            }

            return;
        }

        for (std::size_t row = index; row < index + count; ++row) {
            const auto from = std::size_t(std::find(m_rows.begin(), m_rows.end(), row) - m_rows.begin());
            computeKey(row);
            m_rows.erase(m_rows.begin() + std::ptrdiff_t(from));
            const std::size_t to = placeOf(row);
            m_rows.insert(m_rows.begin() + std::ptrdiff_t(to), row);

            if (to != from) {
                notify({ModelChange::Kind::Moved, from, 1, to});
            }

            notify({ModelChange::Kind::Updated, to, 1});
        }
    }
    void sourceRemapped(const ModelChange& change) override
    {
        const std::size_t count = m_source->count();
        std::vector<std::unique_ptr<TracedValue>> keys(count);

        for (std::size_t row = 0; row < m_keys.size(); ++row) {
            if (const std::size_t now = indexAfter(change, row); now != NoIndex) {
                keys[now] = std::move(m_keys[row]);
            }
        }

        m_keys = std::move(keys);

        for (std::size_t row = 0; row < count; ++row) {
            if (m_keys[row] == nullptr) {
                computeKey(row);
            }
        }

        for (std::size_t& row : m_rows) {
            row = indexAfter(change, row);
        }

        std::vector<std::size_t> rows = sorted();
        std::vector<std::size_t> placeOf(count, NoIndex);

        for (std::size_t place = 0; place < rows.size(); ++place) {
            placeOf[rows[place]] = place;
        }

        std::vector<std::size_t> order(m_rows.size(), NoIndex);

        for (std::size_t place = 0; place < m_rows.size(); ++place) {
            order[place] = m_rows[place] != NoIndex ? placeOf[m_rows[place]] : NoIndex;
        }

        tell(std::move(rows), order);
    }

private:
    void computeKey(std::size_t index)
    {
        auto key = std::make_unique<TracedValue>();

        if (const auto value = call(index); value && module().vm() != nullptr) {
            key->set(module().vm()->machine(), *value);
        }

        m_keys[index] = std::move(key);
    }
    // The rows of a key that could not be computed are the last.
    [[nodiscard]] bool before(std::size_t a, std::size_t b) const
    {
        const Constant& x = m_keys[a]->get();
        const Constant& y = m_keys[b]->get();

        if (isNone(x) || isNone(y)) {
            return isNone(x) == isNone(y) ? a < b : isNone(y);
        }

        const bool less = lessThan(x, y);

        if (less != lessThan(y, x)) {
            return less != m_descending;
        }

        return a < b;
    }
    [[nodiscard]] bool lessThan(const Constant& a, const Constant& b) const
    {
        const auto& x = a.p.data;
        const auto& y = b.p.data;

        if (x.type == ConstantType::IkiInt64 && y.type == ConstantType::IkiInt64) {
            return x.as.ikiInt64 < y.as.ikiInt64;
        }

        if (x.type == ConstantType::IkiReal64 && y.type == ConstantType::IkiReal64) {
            return x.as.ikiReal64 < y.as.ikiReal64;
        }

        if (module().vm() == nullptr) {
            return false;
        }

        NativeContext& context = module().vm()->machine();
        return context.lessThan(a, b);
    }
    [[nodiscard]] std::vector<std::size_t> sorted() const
    {
        std::vector<std::size_t> rows(m_keys.size());
        std::iota(rows.begin(), rows.end(), std::size_t{0});
        std::sort(rows.begin(), rows.end(), [this](std::size_t a, std::size_t b) { return before(a, b); });
        return rows;
    }
    [[nodiscard]] std::size_t placeOf(std::size_t row) const
    {
        const auto place = std::lower_bound(
            m_rows.begin(), m_rows.end(), row, [this](std::size_t a, std::size_t b) { return before(a, b); });
        return std::size_t(place - m_rows.begin());
    }

    // By the index in the source.
    std::vector<std::unique_ptr<TracedValue>> m_keys;
    bool m_descending = false;
};

template <typename Data>
Data& as(const Constant& value)
{
    return static_cast<Data&>(dataOf(value));
}

std::vector<std::size_t> indexesOf(const Constant& list, std::size_t count)
{
    std::vector<std::size_t> indexes;

    for (const Constant& value : asList(list)) {
        indexes.push_back(modelIndex(value, count));
    }

    std::sort(indexes.begin(), indexes.end());
    indexes.erase(std::unique(indexes.begin(), indexes.end()), indexes.end());
    return indexes;
}

} // namespace

void addModels(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    const auto t = Type::typeParameter("T", "T");
    const auto keep = fn({t}, BOOL);
    const auto k = Type::typeParameter("K", "K", TypeConstraint::Ordered);
    const auto trace = [](const void* data, core::common::Tracer& tracer) {
        static_cast<const ModelData&>(*static_cast<const ScriptObject*>(data)).trace(tracer);
    };
    const auto wrap = [](NativeContext& context, const NativeClass& klass, std::shared_ptr<ModelData> data) {
        return context.makeInstance(klass, std::shared_ptr<ScriptObject>(std::move(data)));
    };
    // What a read of the elements depends on, up to date.
    const auto read = [&module](const Constant& value) -> ModelData& {
        ModelData& data = dataOf(value);
        data.refresh();
        track(module, data, ModelData::itemsKey);
        return data;
    };

    // ui::Model<T>.
    auto& model = ui.addClass("Model");
    classes.model = &model;
    model.typeParameters({t});
    model.trace(trace);
    ObjectClass modelClass(module, classes, model, nullptr);
    modelClass.property<ModelData>(
        "count",
        &ModelData::countKey,
        INT,
        [](NativeContext&, ModelData& data) {
            data.refresh();
            return integer(std::int64_t(data.count()));
        },
        nullptr,
        "How many elements it has.");
    auto& filtered = ui.addClass("FilteredModel");
    auto& sorted = ui.addClass("SortedModel");
    classes.filteredModel = &filtered;
    classes.sortedModel = &sorted;
    filtered.typeParameters({t});
    sorted.typeParameters({t});
    filtered.base(model, {t});
    sorted.base(model, {t});
    const auto makeFiltered = [&module, &filtered, wrap](NativeContext& context, Args args) {
        auto data = std::make_shared<FilteredData>(module, context, args[0]);
        const Constant instance = wrap(context, filtered, data);
        // Alive while its function runs, which may start a collection.
        const auto pinned = embed::Value::fromConstant(*module.vm(), instance, filtered.type());
        module.graph().untracked([&] { data->setFunction(context, args[1]); });
        return instance;
    };
    const auto makeSorted = [&module, &sorted, wrap](NativeContext& context, Args args) {
        auto data = std::make_shared<SortedData>(module, context, args[0]);
        const Constant instance = wrap(context, sorted, data);
        const auto pinned = embed::Value::fromConstant(*module.vm(), instance, sorted.type());
        module.graph().untracked([&] { data->setOrder(context, args[1], asBool(args[2])); });
        return instance;
    };
    model
        .property(
            "items",
            Type::list(t),
            [read](NativeContext& context, Args args) {
                const ModelData& data = read(args[0]);
                std::vector<Constant> values;
                values.reserve(data.count());

                for (std::size_t index = 0; index < data.count(); ++index) {
                    values.push_back(data.at(index));
                }

                return context.makeList(std::move(values));
            },
            {},
            "Its elements, in a list of their own: a `for` of the language goes over it.")
        .method("get",
                fn({INT}, t),
                [read](NativeContext&, Args args) {
                    const ModelData& data = read(args[0]);
                    return data.at(modelIndex(args[1], data.count()));
                },
                {"index"})
        .method("indexOf",
                fn({t}, INT),
                [read](NativeContext&, Args args) {
                    const ModelData& data = read(args[0]);

                    for (std::size_t index = 0; index < data.count(); ++index) {
                        if (sameValue(data.at(index), args[1])) {
                            return integer(std::int64_t(index));
                        }
                    }

                    return integer(-1);
                },
                {"value"})
        .method("filtered", fn({keep}, filtered.type()), makeFiltered, {"filter"})
        .method("sorted",
                Type::genericFunction({k}, {fn({t}, k), BOOL}, sorted.type()),
                makeSorted,
                {"key", {"descending", Variant(ikibool_t{false})}});
    model.document(
        {},
        "What a view (`ui::ListView`, ...) shows: elements by their index, which tell their changes one by one. "
        "`ui::ListModel` has its own; `filtered()` and `sorted()` make others from a model, without copying it.");
    model.document("get", "The element at the index, from 0 (the runtime error E0509 out of range).");
    model.document("indexOf",
                   "The index of the first element that is the value (the same object, or an equal text or "
                   "number), -1 when none is.");
    model.document(
        "filtered",
        "The elements that the function keeps, in the same order. It follows the model, and the properties that "
        "the function reads (`tasks.filtered((t) => t.title.contains(search))`).");
    model.document(
        "sorted",
        "The elements in the order of their keys (of the same key: in the order of the model, so a model sorted "
        "twice is sorted by the second key, then by the first). It follows the model and what the function reads.");

    // ui::FilteredModel<T>, ui::SortedModel<T>.
    ObjectClass filteredClass(module, classes, filtered, &modelClass);
    filteredClass.property<FilteredData>(
        "filter",
        &ModelData::filterKey,
        keep,
        [](NativeContext&, FilteredData& data) { return data.function(); },
        [&module](NativeContext& context, FilteredData& data, const Constant& value) {
            data.propertyChanged(ModelData::filterKey);
            module.graph().untracked([&] { data.setFunction(context, value); });
        },
        "The function that says which elements it has.",
        false);
    filtered.document({}, "The elements of another model that a function keeps (`model.filtered(keep)`).");
    ObjectClass sortedClass(module, classes, sorted, &modelClass);
    sortedClass.property<SortedData>(
        "descending",
        &ModelData::descendingKey,
        BOOL,
        [](NativeContext&, SortedData& data) { return boolean(data.descending()); },
        [&module](NativeContext&, SortedData& data, const Constant& value) {
            module.graph().untracked([&] { data.setDescending(asBool(value)); });
        },
        "The greatest keys first (elements of the same key stay in the order of the source).",
        false);
    sorted.method(
        "sortBy",
        Type::genericFunction({k}, {fn({t}, k), BOOL}, NONE),
        [&module](NativeContext& context, Args args) {
            module.graph().untracked([&] { as<SortedData>(args[0]).setOrder(context, args[1], asBool(args[2])); });
            return none();
        },
        {"key", {"descending", Variant(ikibool_t{false})}});
    sorted.document({}, "The elements of another model in the order of a key (`model.sorted(key)`).");
    sorted.document("sortBy", "Another key, and whether the greatest come first (the column of a table chosen).");

    // ui::ListModel<T>.
    auto& list = ui.addClass("ListModel");
    classes.listModel = &list;
    list.typeParameters({t});
    list.base(model, {t});
    const auto listType = Type::list(t);
    list.constructor({optional(listType)},
                     [&module, &list, wrap](NativeContext& context, Args args) {
                         auto data = std::make_shared<ListData>(module);
                         const Constant instance = wrap(context, list, data);

                         if (!isNone(args[0])) {
                             data->insert(context, 0, asList(args[0]));
                         }

                         return instance;
                     },
                     {{"items", Variant()}});
    list.method("append",
                fn({t}, NONE),
                [](NativeContext& context, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.insert(context, data.count(), {args[1]});
                    return none();
                },
                {"value"})
        .method("appendAll",
                fn({listType}, NONE),
                [](NativeContext& context, Args args) {
                    auto& data = as<ListData>(args[0]);
                    const std::vector<Constant> values = asList(args[1]);
                    data.insert(context, data.count(), values);
                    return none();
                },
                {"values"})
        .method("insert",
                fn({INT, t}, NONE),
                [](NativeContext& context, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.insert(context, modelIndex(args[1], data.count() + 1), {args[2]});
                    return none();
                },
                {"index", "value"})
        .method("insertAll",
                fn({INT, listType}, NONE),
                [](NativeContext& context, Args args) {
                    auto& data = as<ListData>(args[0]);
                    const std::vector<Constant> values = asList(args[2]);
                    data.insert(context, modelIndex(args[1], data.count() + 1), values);
                    return none();
                },
                {"index", "values"})
        .method("set",
                fn({INT, t}, NONE),
                [](NativeContext& context, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.set(context, modelIndex(args[1], data.count()), args[2]);
                    return none();
                },
                {"index", "value"})
        .method("touch",
                fn({INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.touch(modelIndex(args[1], data.count()));
                    return none();
                },
                {"index"})
        .method("remove",
                fn({t}, BOOL),
                [](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);

                    for (std::size_t index = 0; index < data.count(); ++index) {
                        if (sameValue(data.at(index), args[1])) {
                            data.remove(index, 1);
                            return boolean(true);
                        }
                    }

                    return boolean(false);
                },
                {"value"})
        .method("removeAt",
                fn({INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.remove(modelIndex(args[1], data.count()), 1);
                    return none();
                },
                {"index"})
        .method("removeAll",
                fn({Type::list(INT)}, NONE),
                [](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.removeIndexes(indexesOf(args[1], data.count()));
                    return none();
                },
                {"indexes"})
        .method("removeWhere",
                fn({keep}, INT),
                [&module](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);
                    std::vector<std::size_t> indexes;

                    for (std::size_t index = 0; index < data.count(); ++index) {
                        const Constant value = data.at(index);
                        auto result = module.vm()->invokeConstant(args[1], std::span<const Constant>(&value, 1));

                        if (!result.ok()) {
                            module.reportError(result.error());
                            return integer(0);
                        }

                        if (asBool(result.value())) {
                            indexes.push_back(index);
                        }
                    }

                    data.removeIndexes(indexes);
                    return integer(std::int64_t(indexes.size()));
                },
                {"remove"})
        .method("move",
                fn({INT, INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& data = as<ListData>(args[0]);
                    data.move(modelIndex(args[1], data.count()), modelIndex(args[2], data.count()));
                    return none();
                },
                {"from", "to"})
        .method("replace",
                fn({listType}, NONE),
                [](NativeContext& context, Args args) {
                    const std::vector<Constant> values = asList(args[1]);
                    as<ListData>(args[0]).replace(context, values);
                    return none();
                },
                {"values"})
        .method("clear", fn({}, NONE), [](NativeContext&, Args args) {
            auto& data = as<ListData>(args[0]);
            data.remove(0, data.count());
            return none();
        });
    list.document({},
                  "The elements that a view shows, changed by the program: a row for each `append()`, `insert()`, "
                  "`removeAt()`, ... (a `list<T>` in a `for` works too: compared again at each change).");
    list.document("init", "A model with the elements of the list (none: empty, `ui::ListModel<Task>()`).");
    list.document("append", "Adds an element at the end.");
    list.document("appendAll", "Adds the elements at the end.");
    list.document("insert", "Adds an element at the index (its count: at the end).");
    list.document("insertAll", "Adds the elements at the index.");
    list.document("set", "Another element at the index: its row stays, with what it shows changed.");
    list.document(
        "touch",
        "The element at the index changed inside (a field of an object, which no binding follows): what shows it "
        "is computed again.");
    list.document("remove", "Removes the first element that is the value; false when none is.");
    list.document("removeAt", "Removes the element at the index.");
    list.document("removeAll", "Removes the elements at the indexes (`view.selectedIndexes`).");
    list.document("removeWhere", "Removes the elements that the function says; returns how many.");
    list.document("move", "Moves an element to another index (the one it has once moved).");
    list.document("replace", "Other elements: those that are in both keep their rows, and go to their new places.");
    list.document("clear", "Removes every element.");
}

} // namespace ikizama::gui::module
