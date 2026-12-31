#include <ikizama/core/common/hostreference.h>
#include <ikizama/core/common/native.h>

#include <cassert>

using namespace ikizama::core::common;

namespace {

bool isObject(const Constant& value)
{
    return value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject != nullptr;
}

} // namespace

// -----------------------------------------------------------------------------------------------------------------
// HostReference
// -----------------------------------------------------------------------------------------------------------------

HostReference::HostReference(const HostReference& other) : m_kind(other.m_kind)
{
    assign(other.m_owner, other.m_value);
}

HostReference& HostReference::operator=(const HostReference& other)
{
    if (this != &other) {
        assign(other.m_owner, other.m_value);
    }

    return *this;
}

HostReference::~HostReference()
{
    unlink();
}

const Constant& HostReference::get() const
{
    assert((!m_owner || m_owner->onItsThread()) && "a host reference used outside the thread of its VM");
    return m_value;
}

void HostReference::reset()
{
    unlink();
    m_value = createConstant();
}

void HostReference::assign(NativeContext& context, const Constant& value)
{
    assign(isObject(value) ? &context.hostReferences() : nullptr, value);
}

void HostReference::assign(HostReferences* owner, const Constant& value)
{
    if (!isObject(value)) {
        owner = nullptr;
    }

    if (owner != m_owner) {
        unlink();
        link(owner);
    }

    m_value = value;

    if (m_owner && m_kind == Kind::Traced) {
        m_owner->written(value);
    }
}

void HostReference::link(HostReferences* owner)
{
    if (owner) {
        owner->add(this);
    }
}

void HostReference::unlink()
{
    if (m_owner) {
        m_owner->remove(this);
    }
}

// -----------------------------------------------------------------------------------------------------------------
// HostReferences
// -----------------------------------------------------------------------------------------------------------------

void HostReferences::detachAll()
{
    while (m_first) {
        auto* reference = m_first;
        m_first = reference->m_next;
        reference->m_value = createConstant();
        reference->m_owner = nullptr;
        reference->m_previous = nullptr;
        reference->m_next = nullptr;
    }

    m_size = 0;
}

void HostReferences::add(HostReference* reference)
{
    assert(onItsThread() && "a host reference used outside the thread of its VM");
    reference->m_owner = this;
    reference->m_previous = nullptr;
    reference->m_next = m_first;

    if (m_first) {
        m_first->m_previous = reference;
    }

    m_first = reference;
    ++m_size;
}

void HostReferences::remove(HostReference* reference)
{
    assert(onItsThread() && "a host reference used outside the thread of its VM");

    if (reference->m_previous) {
        reference->m_previous->m_next = reference->m_next;
    }
    else {
        m_first = reference->m_next;
    }

    if (reference->m_next) {
        reference->m_next->m_previous = reference->m_previous;
    }

    reference->m_owner = nullptr;
    reference->m_previous = nullptr;
    reference->m_next = nullptr;
    --m_size;
}

void HostReferences::clearUnmarked()
{
    for (auto* reference = m_first; reference;) {
        auto* const next = reference->m_next;

        // The objects of the constant pools are always marked.
        if (reference->m_value.p.data.as.ikiObject->mark() == GarbageMarkType::WHITE) {
            remove(reference);
            reference->m_value = createConstant();
        }

        reference = next;
    }
}
