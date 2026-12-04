"""Unit test for front_end_model.py
"""

import front_end_model
import unittest
from pathlib import Path

TEST_DIR = Path(__file__).resolve().parent
TEST_CONFIG_DIR = TEST_DIR/"config"

# Helper function opens file and returns its data
def get_file_data(file_path):
    with open(file_path) as f:
        data = f.read()
    return data

class Test_owned_w_key(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_owned_w_key.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_empty_config_first_word(self):
        "An empty command passed to an empty config."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, [])
        # Note that 'del' is not in words.
        self.assertEqual(set(words), {'<', 'load', 'save', 'setdef', 'prt', 'prtc', 'add', 'userCnt', 'user'})

    def test_owned_item_first_word(self):
        "An empty command passed to a config with an item that can be deleted."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, [])
        self.assertEqual(set(words), {'<', 'load', 'save', 'setdef', 'prt', 'prtc', 'add', 'userCnt', 'user', 'del'})

    def test_owned_item_get_keys(self):
        "Descriptor name passed to descriptor with 2 keys."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        self.baseDescriptor.set_data(self.item, 'user "Barney" id = 11'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['user'])
        self.assertEqual(words, ['"Fred"', '"Barney"'])

    def test_owned_item_add(self):
        "Add command passed to an empty config: the only item that can be added is 'user'."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['add'])
        self.assertEqual(words, ['user'])

    def test_add_key_insert(self):
        "Add 'item key' passed to config with item: 'at' is proposed since there's an item."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'add user "Barney"'.split())
        self.assertEqual(words, ['at'])

    def test_add_key_insert_in_empty(self):
        "Add 'item key' passed empty config: 'at' is not proposed since there's no item yet."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'add user "Barney"'.split())
        self.assertEqual(words, [])

    def test_add_key_insert_at(self):
        "Add 'item key at' passed config with item: the existing item's key is proposed."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'add user "Barney" at'.split())
        self.assertEqual(words, ['"Fred"'])

    def test_empty_del(self):
        "Del command passed to an empty config: nothing can be deleted."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['del'])
        self.assertEqual(words, [])

    def test_owned_item_del(self):
        "Del command passed to an config that contains a deletable item: return name of the item."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['del'])
        self.assertEqual(words, ['user'])

    def test_owned_item_del_get_key(self):
        "Del command with item name passed to an config that contains a deletable item: return possible keys."
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, "del user".split())
        self.assertEqual(words, ['"Fred"'])

    def test_owned_item_del_get_keys(self):
        "Del command with item name passed to an config that contains a deletable item: return 2 possible keys."
        self.baseDescriptor.set_data(self.item, ['user', '"Fred Flintstone"', 'id', '=', '8'])
        self.baseDescriptor.set_data(self.item, ['user', '"Betty Rubble"', 'id', '=', '9'])
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, "del user".split())
        self.assertEqual(words, ['"Fred Flintstone"', '"Betty Rubble"'])

    def test_empty_owned_2_words(self):
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "Fred"'.split())
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc', 'uname', 'id'})

    def test_simple_component_of_owned(self):
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "Fred" id'.split())
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc', '='})

    def test_implicit_add_get_descriptors(self):
        "For implicit add, next word identifies components with possible set."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "Fred"'.split())
        self.assertEqual(words, ['uname', 'id'])

    def test_implicit_add_get_op(self):
        "For implicit add, next word identifies components with possible set."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "Fred" id'.split())
        self.assertEqual(words, ['='])

    def test_component_without_set_fn(self):
        "Simple has no set fn, so word '=' is not included."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['userCnt'])
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc'})

    def test_change_context(self):
        self.baseDescriptor.set_data(self.item, 'user "Fred" id = 8'.split())
        ctxt, component_item = self.baseDescriptor.get_context(self.item, 'user "Fred"'.split())
        words = front_end_model.get_next_words(ctxt, component_item, ['id'])
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc', '='})


class Test_owned_w_counter(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_owned_w_counter.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_empty_config_first_word(self):
        "0 is proposed as index for empty owned."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['ipaddr'])
        self.assertEqual(words, ["0"])

    def test_one_owned_config_first_word(self):
        "next index is included in list of proposed indexes."
        self.baseDescriptor.set_data(self.item, 'ipaddr 0 = 8009'.split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['ipaddr'])
        self.assertEqual(words, ["0", "1"])

    def test_implicit_add(self):
        "Implicit add offers '=' for item that can be implicitly added."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'ipaddr 0'.split())
        self.assertEqual(words, ['='])


class Test_owned_2_single(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_owned_2_single.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_owned_item_add(self):
        "Add command passed to an empty config: there are 2 items that can be added."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['add'])
        self.assertEqual(words, ['ipaddr', 'port'])

    def test_owned_item_exist(self):
        "cmd references an owned item that doesn't need a key."
        self.baseDescriptor.set_data(self.item, "port = 333".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['port'])
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc', '='})

    def test_implicit_add_get_op(self):
        "cmd references a keyless owned item that doesn't exist: implicit add would create it."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['port'])
        # For implicitly added item, the only next word is '='.
        self.assertEqual(words, ['='])

    def test_change_context(self):
        self.baseDescriptor.set_data(self.item, 'ipaddr = 890'.split())
        ctxt, component_item = self.baseDescriptor.get_context(self.item, ['ipaddr'])
        words = front_end_model.get_next_words(ctxt, component_item, [])
        self.assertEqual(set(words), {'<', 'save', 'load', 'setdef', 'prt', 'prtc', '='})


class Test_contained_owned_2_single(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_contained_owned_2_single.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_owned_item_add(self):
        "Add command passed to an empty config: there are 2 items that can be added."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'network add'.split())
        self.assertEqual(words, ['ipaddr', 'port'])

    def test_implicit_add_get_op(self):
        "For implicit add, next word identifies components with possible set."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'network port'.split())
        self.assertEqual(words, ['='])

    def test_owned_item_options_none_created(self):
        "Composite name passed to model without data."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['network'])
        # Note that 'del' is absent because neither component exists.
        self.assertEqual(set(words), {'prt', 'prtc', 'setdef', 'add', 'ipaddr', 'port'})

    def test_owned_item_add_one_created(self):
        "Add command passed to a config with one item added: only the other one can be added."
        self.baseDescriptor.set_data(self.item, "network ipaddr = 14".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'network add'.split())
        self.assertEqual(words, ['port'])

    def test_owned_item_options_one_created(self):
        "Add command passed to a config with one item added: del and add are offered as 2nd word."
        self.baseDescriptor.set_data(self.item, "network ipaddr = 15".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['network'])
        # Note that both add and del are present
        self.assertEqual(set(words), {'add', 'del', 'port', 'ipaddr', 'prt', 'prtc', 'setdef'})

    def test_owned_item_options_both_created(self):
        "Add command passed to a config with one item added: del but not add is offered as 2nd word."
        self.baseDescriptor.set_data(self.item, "network ipaddr = 16".split())
        self.baseDescriptor.set_data(self.item, "network port = 21".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['network'])
        # Note that del but not add are present
        self.assertEqual(set(words), {'del', 'port', 'ipaddr', 'prt', 'prtc', 'setdef'})

    def test_owned_item_del_one_created(self):
        "Add command passed to a config with one item added: only this item can be deleted."
        self.baseDescriptor.set_data(self.item, "network ipaddr = 17".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'network del'.split())
        self.assertEqual(words, ['ipaddr'])

    def test_change_context(self):
        self.baseDescriptor.set_data(self.item, 'network port = 345'.split())
        ctxt, component_item = self.baseDescriptor.get_context(self.item, ['network'])
        words = front_end_model.get_next_words(ctxt, component_item, ['port'])
        self.assertEqual(set(words), {'setdef', 'prt', 'prtc', '='})


class Test_contained(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_contained.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_empty_config_first_word(self):
        "An empty command passed to an empty config."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, [])
        self.assertEqual(set(words), {'<', 'load', 'save', 'setdef', 'prt', 'prtc', 'ipaddr'})

    def test_get_indexes(self):
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, ['ipaddr'])
        self.assertEqual(words, ["0", "1"])

    def test_get_extra_words_for_simple_descriptor(self):
        "Do not return any words when command has extra words beyond the name and identifier of a simple descriptor."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'ipaddr 0 ='.split())
        self.assertEqual(words, [])

    def test_change_context(self):
        ctxt, component_item = self.baseDescriptor.get_context(self.item, 'ipaddr 1'.split())
        words = front_end_model.get_next_words(ctxt, component_item, [])
        self.assertEqual(set(words), {'<', 'save', 'load', 'setdef', 'prt', 'prtc', '='})


class Test_owned_in_owned(unittest.TestCase):
    def setUp(self):
        # Code executed before each test
        cfg = get_file_data(TEST_CONFIG_DIR/"cfg_owned_in_owned.yaml")
        self.baseDescriptor = front_end_model.makeBaseDescriptor(cfg)
        self.item = {}
        self.baseDescriptor.init_data(self.item)

    def test_different_data_in_owned_items(self):
        "Two components have same metadata but different keys."
        self.baseDescriptor.set_data(self.item, "user 77 temp 0 = 44".split())
        self.baseDescriptor.set_data(self.item, "user 89 temp 0 = 56".split())
        self.baseDescriptor.set_data(self.item, "user 89 temp 1 = 78".split())
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user 77 temp'.split())
        # temp is indexed, so implicit add allows the next index after the existing one.
        self.assertEqual(words, ["0", "1"])
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user 89 temp'.split())
        self.assertEqual(words, ["0", "1", "2"])

    def test_implicit_add_get_descriptors(self):
        "For implicit add, next word identifies components with possible set."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "notyet"'.split())
        self.assertEqual(words, ['id', 'temp'])

    def test_implicit_add_get_op(self):
        "For implicit add, next word identifies components with possible set."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "notyet" id'.split())
        self.assertEqual(words, ['='])

    def test_implicit_add_extra_words(self):
        "For implicit add, command contains an extra word beyond the item's name/identifier, so return nothing."
        words = front_end_model.get_next_words(self.baseDescriptor, self.item, 'user "notyet" id ='.split())
        self.assertEqual(words, [])

    def test_change_context(self):
        self.baseDescriptor.set_data(self.item, 'user 888 temp 0 = 41'.split())
        ctxt, component_item = self.baseDescriptor.get_context(self.item, 'user 888 temp 0'.split())
        words = front_end_model.get_next_words(ctxt, component_item, [])
        self.assertEqual(set(words), {'<', 'save', 'load', 'setdef', 'prt', 'prtc', '='})
        ctxt, component_item = self.baseDescriptor.get_context(self.item, 'user 888'.split())
        words = front_end_model.get_next_words(ctxt, component_item, [])
        self.assertEqual(set(words), {'<', 'save', 'load', 'add', 'del', 'setdef', 'prt', 'prtc', 'id', 'temp', 'tempCnt'})

if __name__ == "__main__":
    unittest.main()
