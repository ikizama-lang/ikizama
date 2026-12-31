#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/string.h>

std::ostream& operator<<(std::ostream& os, const ::ikizama::core::common::Constant& obj)
{
    switch (obj.p.data.type) {
        case ::ikizama::core::common::ConstantType::IkiNone:
            os << "none";
            break;
        case ::ikizama::core::common::ConstantType::IkiBool:
            os << (obj.p.data.as.ikiBool ? "true" : "false");
            break;
        case ::ikizama::core::common::ConstantType::IkiInt64:
            os << obj.p.data.as.ikiInt64;
            break;
        case ::ikizama::core::common::ConstantType::IkiReal64:
            os << obj.p.data.as.ikiReal64;
            break;
        case ::ikizama::core::common::ConstantType::IkiObject:
            os << "object";

            if (obj.p.data.as.ikiObject) {
                if (obj.p.data.as.ikiObject->type() == ::ikizama::core::common::IkiObjectType::Function) {
                    os << "@fun@" << obj.p.data.as.ikiObject->toFunctionPtr()->get()->name();
                }
                else if (obj.p.data.as.ikiObject->type() == ::ikizama::core::common::IkiObjectType::RawString) {
                    os << "@string@" << "'" << *obj.p.data.as.ikiObject->toRawStringPtr() << "'";
                }
                else if (obj.p.data.as.ikiObject->type() == ::ikizama::core::common::IkiObjectType::Bytes) {
                    // T65.
                    os << "@bytes@"
                       << ::ikizama::core::common::bytesLiteral(*obj.p.data.as.ikiObject->toRawStringPtr());
                }
                else if (const auto* native = ::ikizama::core::common::nativeFunctionOf(obj); native) {
                    os << "@native@" << native->serializedName() << native->type.signature();
                }
                else {
                    os << "null";
                }
            }

            break;
    }

    return os;
}
