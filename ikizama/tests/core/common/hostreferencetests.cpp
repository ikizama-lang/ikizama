// T79: the handles of the host (TracedValue, WeakValue) and their registry, without a VM.

#include <ikizama/core/common/hostreference.h>
#include <ikizama/core/common/native.h>

#include <sstream>
#include <vector>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;

namespace {

// A NativeContext with only the registry of the handles.
class Context : public NativeContext
{
public:
    std::ostream& out() override
    {
        return m_out;
    }
    Constant makeString(RawString value) override
    {
        return createConstant(std::move(value), objects, IkiObjectType::RawString);
    }
    Constant makeBytes(RawString value) override
    {
        return createConstant(std::move(value), objects, IkiObjectType::Bytes);
    }
    Constant makeInstance(const NativeClass&, std::shared_ptr<void>) override
    {
        return createConstant();
    }
    Constant makeList(std::vector<Constant>) override
    {
        return createConstant();
    }
    HostReferences& hostReferences() override
    {
        return references;
    }

    GarbageObjectsListType objects;
    HostReferences references;

private:
    std::ostringstream m_out;
};

Constant integer(ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

} // namespace

TEST(HostReferenceTests, onlyObjectsAreLinked)
{
    Context context;
    TracedValue traced(context, integer(3));
    EXPECT_FALSE(traced.empty());
    EXPECT_EQ(traced.get().p.data.as.ikiInt64, 3);
    EXPECT_EQ(context.references.size(), 0U);

    traced.set(context, context.makeString("a"));
    EXPECT_EQ(context.references.size(), 1U);
    traced.set(context, integer(4));
    EXPECT_EQ(context.references.size(), 0U);
    traced.reset();
    EXPECT_TRUE(traced.empty());
}

TEST(HostReferenceTests, copiesAreOtherHandles)
{
    Context context;
    const auto text = context.makeString("text");
    std::vector<TracedValue> handles(1);
    handles[0].set(context, text);

    for (int i = 0; i < 10; ++i) {
        handles.push_back(handles.back());
    }

    EXPECT_EQ(context.references.size(), 11U);
    WeakValue weak(context, text);
    WeakValue other;
    other = weak;
    EXPECT_EQ(context.references.size(), 13U);
    handles.erase(handles.begin(), handles.begin() + 5);
    EXPECT_EQ(context.references.size(), 8U);

    for (const auto& handle : handles) {
        EXPECT_EQ(handle.get().p.data.as.ikiObject, text.p.data.as.ikiObject);
    }
}

TEST(HostReferenceTests, unmarkedObjectsAreEmptied)
{
    Context context;
    const auto kept = context.makeString("kept");
    const auto lost = context.makeString("lost");
    TracedValue traced(context, lost);
    WeakValue weak(context, kept);
    WeakValue weakLost(context, lost);
    TracedValue number(context, integer(1));
    // The marking of a collection reached only `kept`.
    kept.p.data.as.ikiObject->markAs(GarbageMarkType::BLACK);
    context.references.clearUnmarked();
    EXPECT_TRUE(traced.empty());
    EXPECT_TRUE(weakLost.empty());
    EXPECT_EQ(weak.get().p.data.as.ikiObject, kept.p.data.as.ikiObject);
    EXPECT_EQ(number.get().p.data.as.ikiInt64, 1);
    EXPECT_EQ(context.references.size(), 1U);
}

TEST(HostReferenceTests, handlesOutliveTheirRegistry)
{
    WeakValue weak;
    TracedValue traced;
    {
        Context context;
        weak.set(context, context.makeString("a"));
        traced.set(context, context.makeString("b"));
        EXPECT_EQ(context.references.size(), 2U);
    }
    EXPECT_TRUE(weak.empty());
    EXPECT_TRUE(traced.empty());
}

TEST(HostReferenceTests, aHandleMovesToTheRegistryOfItsNewValue)
{
    Context first;
    Context second;
    TracedValue traced(first, first.makeString("a"));
    traced.set(second, second.makeString("b"));
    EXPECT_EQ(first.references.size(), 0U);
    EXPECT_EQ(second.references.size(), 1U);
}

TEST(HostReferenceTests, nativeClassesTraceTheirBases)
{
    struct Data
    {
        TracedValue base;
        TracedValue own;
    };
    class Recorder : public Tracer
    {
    public:
        std::vector<ikiobject*> marked;

    protected:
        void mark(const Constant& value) override
        {
            marked.push_back(value.p.data.as.ikiObject);
        }
    };

    Context context;
    NativeClass item("ui", "Item");
    NativeClass button("ui", "Button");
    button.base(item);
    NativeClass plain("ui", "Plain");
    EXPECT_FALSE(button.isTraced());
    item.trace([](const void* data, Tracer& tracer) { tracer(static_cast<const Data*>(data)->base); });
    EXPECT_TRUE(button.isTraced());
    button.trace([](const void* data, Tracer& tracer) { tracer(static_cast<const Data*>(data)->own); });
    EXPECT_FALSE(plain.isTraced());

    Data data;
    data.base.set(context, context.makeString("base"));
    data.own.set(context, context.makeString("own"));
    Recorder recorder;
    button.traceData(&data, recorder);
    ASSERT_EQ(recorder.marked.size(), 2U);
    EXPECT_EQ(recorder.marked[0], data.base.get().p.data.as.ikiObject);
    EXPECT_EQ(recorder.marked[1], data.own.get().p.data.as.ikiObject);
}
