#include "embedding/itemtype.h"

namespace ikizama::gui::embedding {

const module::NativeClass& baseClass(const UiModule::Classes& classes, ItemBase base)
{
    switch (base) {
        case ItemBase::Rectangle:
            return *classes.rectangle;
        case ItemBase::MouseArea:
            return *classes.mouseArea;
        case ItemBase::Flickable:
            return *classes.flickable;
        case ItemBase::Item:
            break;
    }

    return *classes.item;
}

const module::ItemClass& baseItemClass(const UiModule::Classes& classes, ItemBase base)
{
    switch (base) {
        case ItemBase::Rectangle:
            return *classes.rectangleClass;
        case ItemBase::MouseArea:
            return *classes.mouseAreaClass;
        case ItemBase::Flickable:
            return *classes.flickableClass;
        case ItemBase::Item:
            break;
    }

    return *classes.itemClass;
}

} // namespace ikizama::gui::embedding
