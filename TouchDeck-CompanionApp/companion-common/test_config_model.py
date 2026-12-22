import unittest

from config_model import MAX_METRIC_ID, clean_stream_label, metric_id_for, normalize_config, sensor_key


def metric(key, metric_id, label=""):
    return {
        "id": metric_id,
        "name": key.upper(),
        "display_name": key,
        "source": "test",
        "wmi_identifier": key,
        "unit": "%",
        "custom_label": label,
    }


class ConfigMigration(unittest.TestCase):
    def test_panels_default_and_invalid_lists(self):
        for value in (None, "tablet", {}, 1):
            self.assertEqual([], normalize_config({"panels": value})["panels"])
        self.assertEqual([], normalize_config({})["panels"])

    def test_panels_normalize_deduplicate_and_limit(self):
        original = {"panels": [None, "tablet", {}, {"address": "bad/path"},
            {"address": " Tablet.Local:08080 ", "key": "ab" * 32},
            {"address": "tablet.local:8080", "key": "cd" * 32},
            {"address": "second", "key": "XX" * 32}, {"address": "second:80"},
            {"address": "third", "key": "short"}, {"address": "fourth"},
            {"address": "fifth"}]}
        panels = normalize_config(original)["panels"]
        self.assertEqual(["tablet.local:8080", "second", "third", "fourth"],
                         [p["address"] for p in panels])
        self.assertEqual(["ab" * 32, "", "", ""], [p["key"] for p in panels])
        self.assertEqual(" Tablet.Local:08080 ", original["panels"][4]["address"])

    def test_panels_drop_invalid_addresses(self):
        for address in ("", "a:0", "a:65536", "a:bad", "a:", "a:b:c", "a b",
                        "http://tablet", "a@b", "-tablet", "tablet..local", "tablet..", 123):
            with self.subTest(address=address):
                self.assertEqual([], normalize_config({"panels": [{"address": address}]})["panels"])

    def test_existing_ids_survive_reordering(self):
        config = normalize_config({"metrics": [metric("cpu", 1), metric("gpu", 7)]})
        config["metrics"].reverse()
        migrated = normalize_config(config)
        self.assertEqual([7, 1], [m["id"] for m in migrated["metrics"]])

    def test_deselected_sensor_keeps_its_id(self):
        config = normalize_config({"metrics": [metric("cpu", 1), metric("gpu", 2)]})
        config["metrics"] = [config["metrics"][0]]
        config = normalize_config(config)
        self.assertEqual(2, metric_id_for(config, "gpu"))

    def test_duplicate_and_invalid_ids_are_repaired(self):
        config = normalize_config({"metrics": [metric("cpu", 4), metric("gpu", 4), metric("ram", 999)]})
        ids = [m["id"] for m in config["metrics"]]
        self.assertEqual(3, len(set(ids)))
        self.assertTrue(all(1 <= value <= MAX_METRIC_ID for value in ids))

    def test_id_above_the_deck_limit_moves_to_an_unknown_id(self):
        config = normalize_config({
            "metrics": [metric("ram", 40), metric("cpu", 1)],
            "metric_ids": {"ram": 40, "cpu": 1, "gpu": 2},
        })
        self.assertEqual([3, 1], [m["id"] for m in config["metrics"]])
        self.assertEqual({"ram": 3, "cpu": 1, "gpu": 2}, config["metric_ids"])

    def test_remembered_id_does_not_take_a_selected_one(self):
        for order in (["ram", "cpu"], ["cpu", "ram"]):
            ids = {"ram": 40, "cpu": 1}
            config = normalize_config({"metrics": [metric(k, ids[k]) for k in order],
                                       "metric_ids": {"ram": 1, "cpu": 1}})
            self.assertEqual({"cpu": 1, "ram": 2}, {m["wmi_identifier"]: m["id"] for m in config["metrics"]})

    def test_full_id_map_reuses_a_deselected_sensor(self):
        ids = {"s%d" % n: n for n in range(1, MAX_METRIC_ID + 1)}
        config = normalize_config({"metrics": [metric("s1", 1)], "metric_ids": ids})
        self.assertEqual(2, metric_id_for(config, "new", keep=["s1", "new"]))
        self.assertNotIn("s2", config["metric_ids"])
        self.assertEqual(3, metric_id_for(config, "next", keep=["s1", "new", "next"]))
        self.assertEqual(2, config["metric_ids"]["new"])

    def test_high_id_with_a_full_map_spares_selected_sensors(self):
        ids = {"s%d" % n: n for n in range(1, MAX_METRIC_ID + 1)}
        config = normalize_config({"metrics": [metric("new", 99), metric("s1", 1)], "metric_ids": ids})
        self.assertEqual([2, 1], [m["id"] for m in config["metrics"]])

    def test_old_oled_layout_is_removed(self):
        config = normalize_config({"metrics": [], "layout": {"row_mode": 0}})
        self.assertNotIn("layout", config)

    def test_stream_labels_are_ascii_and_firmware_sized(self):
        self.assertEqual("CPU package 123", clean_stream_label("CPU package 123456"))
        self.assertEqual("GPU", clean_stream_label("GPU\u2603"))

    def test_sensor_key_matches_existing_identity_rule(self):
        self.assertEqual("/cpu/0/load/0", sensor_key({"wmi_identifier": "/cpu/0/load/0"}))
        self.assertEqual("psutil_CPU", sensor_key({"source": "psutil", "display_name": "CPU"}))


if __name__ == "__main__":
    unittest.main()
