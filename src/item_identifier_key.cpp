#include "item_identifier_key.h"
#include "cfg_mgr_contained_aggregate.h"
#include "cfg_mgr_dbg.h"
#include "cfg_mgr_descriptor.h"
#include "cfg_mgr_owned_aggregate.h"
#include <cassert>
#include <cstring> // strcmp

using namespace std;

namespace cfg_mgr
{

// Eval phase.
// Output itemIdx that matches key. If there is no match, set index = count.
// Returns false if key is invalid, i.e. bad format.
// @pre command is not empty.
bool Item_identifier_key::get_indexEval(Command_stack *cmd, const Owned_aggregate &aggr,
                                        const uint8_t *pParentItem, unsigned &itemIdx,
                                        unsigned count) const
{
    DBG_PRT("%s: item '%s' key %p count %u\n", __PRETTY_FUNCTION__,
            aggr.getData()->pDesc->getName(), aggr.m_data->m_keyAggr, count);

    const char *key = pop_key(cmd, aggr);
    if (not key)
    {
        return false;
    }

    if (pParentItem == nullptr)
    {
        // Implicit add, which means there are no items, so any key is new and thus valid.
        return true;
    }
    find_key(key, aggr, pParentItem, itemIdx, count);
    return true;
}

// Add eval and exec phases.
// Verify key (and pop it from cmd): fail if the key already exists.
// If cmd is "<key>", output itemIdx is count, to add the new item at the end.
// If cmd is "<key> at <existing key>", output itemIdx is that of <existing key>, to
// insert the new item before that key.
// @param key - output, the key for use in exec phase.
bool Item_identifier_key::get_indexAdd(Command_stack *cmd, const Owned_aggregate &aggr,
                                       const uint8_t *pParentItem, unsigned &itemIdx,
                                       const char *&key) const
{
    DBG_PRT("%s: item '%s' key %p\n", __PRETTY_FUNCTION__, aggr.getData()->pDesc->getName(),
            aggr.m_data->m_keyAggr);

    assert(pParentItem != nullptr);
    auto prt = aggr.getData()->pDesc->m_mgr_service->m_print;
    key = pop_key(cmd, aggr);
    if (not key)
    {
        return false;
    }

    if (find_key(key, aggr, pParentItem, itemIdx, aggr.getCount(pParentItem)))
    {
        prt("Invalid: '%s' %s already exists.\n", aggr.getData()->pDesc->getName(), key);
        return false;
    }

    if (cmd->getCount() == 0)
    {
        // Command is done: itemIdx=count.
        return true;
    }

    if (!((cmd->getCount() == 2) && (strcmp(cmd->getTop(), "at") == 0)))
    {
        prt("Invalid: '%s' expect 'at' and a key.\n", aggr.getData()->pDesc->getName(), key);
        return false;
    }
    // pop 'at'.
    cmd->pop();
    const char *at_key = pop_key(cmd, aggr);
    if (not at_key)
    {
        return false;
    }

    if (not find_key(at_key, aggr, pParentItem, itemIdx, aggr.getCount(pParentItem)))
    {
        prt("Invalid: '%s' %s doesn't exist.\n", aggr.getData()->pDesc->getName(), at_key);
        return false;
    }
    // Command is done: itemIdx is the index of the key after the word 'at' in cmd.
    return true;
}

// Delete eval and exec phases.
// return false if there's no item matching the key, else return true and the corresponding index.
bool Item_identifier_key::get_indexDel(Command_stack *cmd, const Owned_aggregate &aggr,
                                       const uint8_t *pParentItem, unsigned &itemIdx) const
{
    DBG_PRT("%s: item '%s' key %p\n", __PRETTY_FUNCTION__, aggr.getData()->pDesc->getName(),
            aggr.m_data->m_keyAggr);

    assert(pParentItem != nullptr);
    const char *key = pop_key(cmd, aggr);
    if (not key)
    {
        return false;
    }

    if (find_key(key, aggr, pParentItem, itemIdx, aggr.getCount(pParentItem)))
    {
        return true;
    }

    // Does not happen in exec phase, since it is checked in eval phase.
    aggr.getData()->pDesc->m_mgr_service->m_print("Invalid: '%s' %s doesn't exist.\n",
                                                  aggr.getData()->pDesc->getName(), key);
    return false;
}

// k - key in string format.
// Use the key's set function to translate the string format to the in-memory value.
void Item_identifier_key::set_key(const Owned_aggregate &aggr, uint8_t *pItem, const char *key) const
{
    DBG_PRT("%s: item '%s' key %s\n", __PRETTY_FUNCTION__, aggr.getData()->pDesc->getName(), key);

    if (key == nullptr)
    {
        // During load from store, key is not available when the item is added.
        return;
    }
    uint8_t *pKeyItem = aggr.m_data->m_keyAggr->getFirstItem(pItem);
    aggr.m_data->m_keyAggr->getData()->pDesc->set(pKeyItem, key);
}

// From pItem, return a prefix addition containing the descriptor name and key of the item.
string Item_identifier_key::getPrintPrefixAdd(const Owned_aggregate &aggr, const uint8_t *pItem,
                                              unsigned index) const
{
    DBG_PRT("%s: item '%s' index %u at %p\n", __PRETTY_FUNCTION__, aggr.getData()->pDesc->getName(),
            index, pItem);

    string p = aggr.getData()->pDesc->getName();
    const uint8_t *pKeyItem = aggr.m_data->m_keyAggr->getFirstItem(pItem);
    string key = aggr.m_data->m_keyAggr->getData()->pDesc->to_string(pKeyItem);
    return p + " " + key + " ";
}

// Exec phase.
// Pop the key from the cmd stack and return it, and update itemIdx to the index of the item
// with this key. If no existing item has this key, set itemIdx to the next value.
string Item_identifier_key::extractId(const Owned_aggregate &aggr, Command_stack *cmd,
                                      const uint8_t *pParentItem, unsigned &itemIdx) const
{
    const char *key = cmd->getTop();
    cmd->pop();

    find_key(key, aggr, pParentItem, itemIdx, aggr.getCount(pParentItem));
    return key;
}

const char *Item_identifier_key::pop_key(Command_stack *cmd, const Owned_aggregate &aggr) const
{
    if (cmd->getCount() == 0)
    {
        aggr.getData()->pDesc->m_mgr_service->m_print("Invalid: missing key.\n");
        return nullptr;
    }
    const char *key = cmd->getTop();
    cmd->pop();

    // Use set function's eval function (i.e. with pItem=nullptr) to check if key is valid.
    if (not aggr.m_data->m_keyAggr->getData()->pDesc->set(nullptr, key))
    {
        return nullptr;
    }
    return key;
}

// Set itemIdx of the item with the input key. If key is not found, set itemIdx to count.
// @param key - string representation of key.
// return true iff key is found in existing items.
bool Item_identifier_key::find_key(const char *key, const Owned_aggregate &aggr,
                                   const uint8_t *pParentItem, unsigned &itemIdx,
                                   unsigned count) const
{
    for (itemIdx = 0; itemIdx < count; ++itemIdx)
    {
        // Get the owned item, and from that get its component, the key.
        const uint8_t *pItem = aggr.getItemAtIndex(pParentItem, itemIdx);
        const uint8_t *pKeyItem = aggr.m_data->m_keyAggr->getFirstItem(pItem);
        string candidate_key = aggr.m_data->m_keyAggr->getData()->pDesc->to_string(pKeyItem);

        if (strcmp(key, candidate_key.c_str()) == 0)
        {
            DBG_PRT("%s: item '%s' match index %u.\n", __PRETTY_FUNCTION__,
                    aggr.getData()->pDesc->getName(), itemIdx);
            return true;
        }
    }
    DBG_PRT("%s: item '%s' no match: itemIdx=count %u.\n", __PRETTY_FUNCTION__,
            aggr.getData()->pDesc->getName(), itemIdx);
    return false;
}

} // namespace cfg_mgr
