#include "embedding/hostmodel.h"

#include "module/classes.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace ikizama::gui {

core::common::Type HostModel::modelType(const UiModule& ui, const core::common::Type& element)
{
    return ui.classes().model->type().withTypeArguments({element});
}

core::common::Constant HostModel::value(core::common::NativeContext& context)
{
    if (const core::common::Constant& instance = m_instance.get(); core::common::hostInstanceOf(instance) != nullptr) {
        return instance;
    }

    const core::common::Constant instance =
        context.makeInstance(*module().classes().model, std::static_pointer_cast<ScriptObject>(shared_from_this()));
    m_instance.set(context, instance);
    return instance;
}

core::common::Constant HostModel::at(std::size_t index) const
{
    if (m_elements.size() < count()) {
        m_elements.resize(count());
    }

    if (index >= m_elements.size()) {
        throw std::out_of_range("an element of a model out of its range");
    }

    auto& slot = m_elements[index];

    if (!slot) {
        embed::Vm* vm = module().vm();

        if (vm == nullptr) {
            return core::common::createConstant();
        }

        // The value made is alive while `made` is, until the slot holds it.
        const embed::Value made = const_cast<HostModel&>(*this).element(*vm, index);
        slot = std::make_unique<core::common::TracedValue>(vm->context(), made.toConstant(vm->context()));
    }

    return slot->get();
}

void HostModel::trace(core::common::Tracer& tracer) const
{
    ModelData::trace(tracer);

    for (const auto& element : m_elements) {
        if (element) {
            tracer(*element);
        }
    }
}

void HostModel::inserted(std::size_t index, std::size_t count)
{
    if (index <= m_elements.size()) {
        std::vector<std::unique_ptr<core::common::TracedValue>> made(count);
        m_elements.insert(m_elements.begin() + std::ptrdiff_t(index),
                          std::make_move_iterator(made.begin()),
                          std::make_move_iterator(made.end()));
    }

    told({ModelChange::Kind::Inserted, index, count});
}

void HostModel::removed(std::size_t index, std::size_t count)
{
    if (index < m_elements.size()) {
        const auto first = m_elements.begin() + std::ptrdiff_t(index);
        m_elements.erase(first, first + std::ptrdiff_t(std::min(count, m_elements.size() - index)));
    }

    told({ModelChange::Kind::Removed, index, count});
}

void HostModel::moved(std::size_t index, std::size_t count, std::size_t to)
{
    if (index + count <= m_elements.size() && to + count <= m_elements.size()) {
        std::vector<std::unique_ptr<core::common::TracedValue>> range;
        const auto first = m_elements.begin() + std::ptrdiff_t(index);
        range.insert(
            range.end(), std::make_move_iterator(first), std::make_move_iterator(first + std::ptrdiff_t(count)));
        m_elements.erase(first, first + std::ptrdiff_t(count));
        m_elements.insert(m_elements.begin() + std::ptrdiff_t(to),
                          std::make_move_iterator(range.begin()),
                          std::make_move_iterator(range.end()));
    }
    else {
        m_elements.clear();
    }

    told({ModelChange::Kind::Moved, index, count, to});
}

void HostModel::updated(std::size_t index, std::size_t count)
{
    for (std::size_t i = index; i < index + count && i < m_elements.size(); ++i) {
        m_elements[i].reset();
    }

    told({ModelChange::Kind::Updated, index, count});
}

void HostModel::reset()
{
    m_elements.clear();
    told({ModelChange::Kind::Reset});
}

void HostModel::told(const ModelChange& change)
{
    // Elements made by an earlier count that the change does not account for are made again.
    if (m_elements.size() > count()) {
        m_elements.resize(count());
    }

    notify(change);
}

} // namespace ikizama::gui
