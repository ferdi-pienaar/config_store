#include "cfg_mgr_owned_aggregate.h"
#include "cfg_mgr_contained_aggregate.h"
#include "cfg_mgr_descriptor.h"
#include "cfg_mgr_cmd_stack.h"
#include "cfg_mgr_cmd_ctxt.h"
#include "cfg_mgr_dbg.h"
#include "item_identifier.h"
#include <stdlib.h> // malloc
#include <cstring> // memset, strcmp, memcpy
#include <cassert>

using namespace std;

namespace cfg_mgr
{

Owned_aggregate::Owned_aggregate(const Owned_aggregate_data * d): m_data(d)
{
    // Get the strategy we need: if this object has a key aggregate, we need a key strategy.
    m_identifier = Item_identifier::make_Identifier(m_data->m_keyAggr);
}

// Return address of the first item in the item array, or nullptr if there are
// no items allocated.
// pParentItem: pointer to parent item; from this the aggregate obtains the
//              address of the first item in the array that it links to the parent.
//
uint8_t * Owned_aggregate::getFirstItem(const uint8_t * pParentItem) const
{
    return *(uint8_t **)(pParentItem + getData()->offset); // location is a pointer to the OWNED item
}

// Return the number of items in the component's array
// xxx we should use a fixed-size integer for the return value?
unsigned Owned_aggregate::getCount(const uint8_t * pParentItem) const
{
    if (m_data->m_counterAggr == nullptr)
    {
        // If there's no counter, then count is just 0 (absence) or 1 (presence)
        return (getFirstItem(pParentItem) == nullptr) ? 0 : 1;
    }

    const uint8_t * pCount = pParentItem + m_data->m_counterAggr->getData()->offset;

    switch (m_data->m_counterAggr->getData()->pDesc->getLen())
    {
    case sizeof(uint8_t):
        return (unsigned)(*pCount);

    case sizeof(uint16_t):
        return (unsigned)(*((uint16_t *)pCount));

    case sizeof(uint32_t):
        return (unsigned)(*((uint32_t *)pCount));

    default:
        assert(false && "Invalid counter len");
    }
    return 0;
}

// Set value in RAM that records the number of items in the array of items
// xxx we should use a fixed-size integer for 'count' arg?
void Owned_aggregate::setCount(uint8_t * pParentItem, unsigned int count) const
{
    if (m_data->m_counterAggr == nullptr)
    {
        // There is no counter, which is mandatory if maxCount > 1.
        // Auto-generated configs comply with this.
        assert(getData()->maxCount == 1);
        return;
    }

    DBG_PRT("%s: %s count=%d, %d bytes at %p\n",
            __PRETTY_FUNCTION__, getData()->pDesc->getName(), count,
            m_data->m_counterAggr->getData()->pDesc->getLen(), pParentItem + m_data->m_counterAggr->getData()->offset);

    // This limit is checked before creating owned items, enforce it here.
    assert(count <= getData()->maxCount);

    uint8_t * pCount = pParentItem + m_data->m_counterAggr->getData()->offset;

    switch (m_data->m_counterAggr->getData()->pDesc->getLen())
    {
    case sizeof(uint8_t):
    {
        assert(count <= UINT8_MAX);
        *pCount = count;
        break;
    }

    case sizeof(uint16_t):
    {
        assert(count <= UINT16_MAX);
        *((uint16_t *)pCount) = count;
        break;
    }

    case sizeof(uint32_t):
    {
        assert(count <= UINT32_MAX);
        *((uint32_t *)pCount) = count;
        break;
    }

    default:
        assert(false && "Invalid counter len");
    }
}

// Free memory of items, if any.  This is called when setting the parent
// item to default -- the default for OWNed components is that there are none.
//
void Owned_aggregate::freeItems(uint8_t * pParentItem) const
{
    uint8_t ** ppItems = (uint8_t **)(pParentItem + getData()->offset);

    if (*ppItems == nullptr)
    {
        // Sanity check: if the pointer is nullptr, there are no items.
        assert(getCount(pParentItem) == 0);
        return;
    }

    // Sanity check: there's a pointer to items, so there are items to free
    assert(getCount(pParentItem) > 0);
    DBG_PRT("freeItems: %u at %p\n", getCount(pParentItem), *ppItems);
    free(*ppItems);
    *ppItems = nullptr;
    setCount(pParentItem, 0);
}

// Evaluate a command: the parent composite removed the cmd word that identifies this component,
// here we pop the index or key if necessary and hand over to component descriptor.
bool Owned_aggregate::evalCmd(Command_stack * cmd, uint8_t * pParentItem, Command_stack::eCmOp &op) const
{
    DBG_PRT("%s: item '%s'\n", __PRETTY_FUNCTION__, getData()->pDesc->getName());

    unsigned itemIdx = 0;
    unsigned count = (pParentItem == nullptr) ? 0 : getCount(pParentItem);

    if (!m_identifier->get_indexEval(cmd, *this, pParentItem, itemIdx, count))
    {
        return false;
    }

    if (itemIdx >= getData()->maxCount)
    {
        getData()->pDesc->m_mgr_service->m_print("Invalid: '%s' number %u, max %u.\n",
            getData()->pDesc->getName(), itemIdx + 1, getData()->maxCount);
        return false;
    }

    uint8_t * pItem = nullptr;
    if (pParentItem != nullptr)
    {
        // Our parent item is not implicitly added, so this item's memory may exist.
        pItem = getItemAtIndex(pParentItem, itemIdx);
    }

    if (!getData()->pDesc->evalCmd(cmd, pItem, op))
    {
        DBG_PRT("%s: item '%s': invalid by component.\n", __PRETTY_FUNCTION__, getData()->pDesc->getName());
        return false;
    }

    // Component found cmd valid, now check if this implicit add.
    if (itemIdx < count)
    {
        DBG_PRT("%s: item '%s': valid index %u.\n", __PRETTY_FUNCTION__, getData()->pDesc->getName(), itemIdx);
        return true;
    }

    // Here itemIdx == count, so it may be implicit add due to Command_stack::CM_SET.
    if (op == Command_stack::CM_SET)
    {
        DBG_PRT("%s: item '%s': implict add for index %u.\n", __PRETTY_FUNCTION__, getData()->pDesc->getName(), itemIdx);
        return true;
    }

    getData()->pDesc->m_mgr_service->m_print("Invalid: index %u for owned '%s' for op %s (%u).\n",
                                          itemIdx, getData()->pDesc->getName(), Command_stack::OpString(op), op);
    return false;
}

// Evaluate add command.
// @pre pItem != nullptr, cmd count is 0 or 1, optional index or mandatory key.
bool Owned_aggregate::evalAdd(Command_stack * cmd, uint8_t * pItem) const
{
    DBG_PRT("%s: item '%s' at %p\n", __PRETTY_FUNCTION__, getData()->pDesc->getName(), pItem);

    assert(pItem != nullptr);

    if (getCount(pItem) >= getData()->maxCount)
    {
        getData()->pDesc->m_mgr_service->m_print("Invalid: can't add '%s' (max %u).\n", getData()->pDesc->getName(), getData()->maxCount);
        return false;
    }

    unsigned int cnt = getCount(pItem); // number of items currently in array

    // If there is another cmd word, it must be an id (index or key). If there isn't, add item at end.
    unsigned int itemIdx = cnt;
    const char *unused_key = nullptr; // Don't need the value of the key in eval phase.
    if (!m_identifier->get_indexAdd(cmd, *this, pItem, itemIdx, unused_key))
    {
        return false;
    }

    DBG_PRT("%s: count=%u itemIdx=%u\n", __PRETTY_FUNCTION__, cnt, itemIdx);

    if (itemIdx > cnt)
    {
        getData()->pDesc->m_mgr_service->m_print("Invalid: index %u out of range (0.. %u).\n", itemIdx, cnt);
        return false;
    }
    return true;
}

// Handle command 'add' on command line
// @pre pItem != nullptr, cmd count is 0 or 1, item identifier (optional index or mandatory key).
// @return true iff OK.
bool Owned_aggregate::handleAdd(Command_stack * cmd, uint8_t * pItem) const
{
    unsigned int itemIdx = getCount(pItem);
    const char *id = nullptr;
    m_identifier->get_indexAdd(cmd, *this, pItem, itemIdx, id);
    return add(pItem, itemIdx, id) != nullptr;
}

// Evaluate command 'del' on command line.
// @pre pItem != nullptr, cmd count is 0 or 1, optional index.
bool Owned_aggregate::evalDel(Command_stack * cmd, uint8_t * pItem) const
{
    DBG_PRT("%s: item '%s' at %p\n", __PRETTY_FUNCTION__, getData()->pDesc->getName(), pItem);

    assert(pItem != nullptr);

    unsigned int count = getCount(pItem); // number of items currently in array

    DBG_PRT("%s: count=%u\n", __PRETTY_FUNCTION__, count);

    if (count == 0)
    {
        getData()->pDesc->m_mgr_service->m_print("Invalid: currently no '%s'.\n", getData()->pDesc->getName());
        return false;
    }

    unsigned int itemIdx = 0; // unused here in eval phase.
    if (!m_identifier->get_indexDel(cmd, *this, pItem, itemIdx))
    {
        // Mandatory index not in cmd, or key does not match an existing item.
        return false;
    }

    if (itemIdx >= count)
    {
        getData()->pDesc->m_mgr_service->m_print("Invalid: index %u out of range (0.. %u).\n",
                                                 itemIdx, count - 1);
        return false;
    }
    return true;
}

// Handle command 'del' on command line
// @pre pItem != nullptr, cmd count is 0 or 1, optional index.
// @return true iff OK.
bool Owned_aggregate::handleDel(Command_stack * cmd, uint8_t * pItem) const
{
    unsigned int itemIdx = 0;
    m_identifier->get_indexDel(cmd, *this, pItem, itemIdx);
    del(pItem, itemIdx);
    return true;
}

// Add OWNED item in RAM.
// @pre count is in range, i.e. after new item is added, cnt <= maxCount.
// This allocates memory for the new item, sets it to default values,
// increments the corresponding counter, and, if the identifier is of type 'key', sets the key.
// @return pointer to new allocated memory, or nullptr in case of failure
uint8_t * Owned_aggregate::add(uint8_t * pParentItem, unsigned int itemIdx, const char *id) const
{
    unsigned cnt = getCount(pParentItem);
    assert(cnt < getData()->maxCount);
    item_len_t componentLen = getData()->pDesc->getLen();

    // Reallocate memory, and save pointer in the same location
    uint8_t ** ppItems = (uint8_t **)(pParentItem + getData()->offset);

    DBG_PRT("%s: %d * %d at %p + %d (%p), currently %p\n",
            __PRETTY_FUNCTION__, cnt+1, componentLen, pParentItem, getData()->offset, ppItems, *ppItems);

    uint8_t * pNewMem = (uint8_t *)realloc(*ppItems, (cnt + 1) * componentLen);
    if (pNewMem == nullptr)
    {
        getData()->pDesc->m_mgr_service->m_print("No %u for %s\n", componentLen, getData()->pDesc->getName());
        return nullptr;
    }

    // Memory successfully allocated, so reference the (possibly new) memory.
    *ppItems = pNewMem;

    uint8_t * pNewItem = pNewMem + itemIdx * componentLen;

    if (itemIdx < cnt)
    {
        // New item is not at the end: this is an insert, so move displaced items.
        memmove(pNewItem + componentLen, // dest
                pNewItem, // src: location of new item
                (cnt - itemIdx) * componentLen);
    }

    // Initialize added item with default values. First memset to ensure
    // counters, which have no setDefault fn, are 0 (also sets pointers to owned to nullptr).
    memset(pNewItem, 0, getData()->pDesc->getLen());
    getData()->pDesc->setDefault(pNewItem);

    DBG_PRT("%s: pNewMem=%p\n", __PRETTY_FUNCTION__, pNewMem);

    m_identifier->set_key(*this, pNewItem, id);

    setCount(pParentItem, cnt + 1);
    return pNewItem;
}

// Del OWNED item.
// This re-allocates the necessary memory, updates the counter if necessary,
// and sets the pointer to the memory to nullptr if it's all been freed.
void Owned_aggregate::del(uint8_t * pParentItem, unsigned int itemIdx) const
{
    uint8_t ** ppItems = (uint8_t **)(pParentItem + getData()->offset);
    item_len_t componentLen = getData()->pDesc->getLen();
    unsigned cnt = getCount(pParentItem);

    assert(*ppItems != nullptr);
    assert(cnt > 0);
    assert(itemIdx < cnt);

    DBG_PRT("del at %p index %d len %d\n", *ppItems, itemIdx, componentLen);

    // Shift down items to occupy the memory vacated by deleted item
    memmove(*ppItems + itemIdx * componentLen,
            *ppItems + (itemIdx + 1) * componentLen,
            (cnt - itemIdx - 1) * componentLen);

    // Reallocate memory, and save pointer in the same location
    *ppItems = (uint8_t *)realloc(*ppItems, (cnt - 1) * componentLen);

    // xxx realloc should return nullptr if memory to be allocated is 0, but it doesn't seem to...
    if (cnt == 1)
    {
        *ppItems = nullptr;
    }
    setCount(pParentItem, cnt - 1);
}

// From index, return the pointer to component item in this aggregate.
// Because this function is called during loading, items are created as needed.
//
// idx: (in) index of wanted component, 1 larger than the index previously
//           passed to this method for the same id in the same composite
// pParentItem: (in) the owning item
//
// @return the wanted item, or nullptr
//
uint8_t * Owned_aggregate::getComponentItem(unsigned idx, uint8_t * pParentItem) const
{
    return add(pParentItem, idx, nullptr);
}

// For owned aggregate, the print prefix contains either the index or the key.
string Owned_aggregate::getPrintPrefixAdd(const uint8_t * pItem, unsigned index) const
{
    return m_identifier->getPrintPrefixAdd(*this, pItem, index);
}

// From command, pop an ID (it may be an index or a key) and return it as a string.
string Owned_aggregate::extractId(Command_stack * cmd, uint8_t *pParentItem, unsigned &itemIdx) const
{
    return m_identifier->extractId(*this, cmd, pParentItem, itemIdx);
}

} // namespace cfg_mgr
