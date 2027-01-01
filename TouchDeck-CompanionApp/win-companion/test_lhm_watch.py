"""Tests for the LHM crash watch and for dropping readings that stopped."""

import os
import subprocess
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "companion-common"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import lhm_watch
import touchdeck_companion as core

EXE = r"C:\Tools\LHM\LibreHardwareMonitor.exe"
CRASH = 0xE0434352


class FakeProcess:
    def __init__(self, path=EXE):
        self.path = path
        self.code = None

    def running(self):
        return self.code is None

    def exit_code(self):
        return self.code

    def close(self):
        pass


class Watch(unittest.TestCase):
    def setUp(self):
        self.live = FakeProcess()
        self.run_task = mock.Mock(return_value=True)
        self.watch = lhm_watch.LhmWatch(find=lambda: self.live, run_task=self.run_task,
                                        launch=mock.Mock())
        self.watch.notify = self.notify = mock.Mock()

    def step(self, now, needed=True, has_readings=False):
        self.watch.step(needed, has_readings, now)

    def end(self, code):
        self.live.code = code
        self.live = None

    def title(self):
        return self.notify.call_args[0][0]

    def test_crash_runs_the_task_and_says_so_once_it_is_back(self):
        self.step(0)
        self.end(CRASH)
        self.step(5)
        self.run_task.assert_called_once_with(EXE)
        self.notify.assert_not_called()
        self.live = FakeProcess()
        self.step(10)
        self.assertIn("restarted", self.title())
        self.assertFalse(self.watch.can_start())

    def test_closed_by_the_user_is_left_alone(self):
        self.step(0)
        self.end(0)
        for now in range(5, 200, 5):
            self.step(now)
        self.run_task.assert_not_called()
        self.notify.assert_not_called()
        self.assertTrue(self.watch.can_start())

    def test_crash_without_a_task_offers_the_tray_menu(self):
        self.run_task.return_value = False
        self.step(0)
        self.end(CRASH)
        self.step(5)
        self.step(10)
        self.notify.assert_called_once()
        self.assertIn("tray icon", self.notify.call_args[0][1])
        self.assertTrue(self.watch.can_start())

    def test_task_that_does_not_bring_it_back_is_reported_once(self):
        self.step(0)
        self.end(CRASH)
        for now in range(5, 100, 5):
            self.step(now)
        self.run_task.assert_called_once()
        self.notify.assert_called_once()
        self.assertIn("not running", self.title())

    def test_restarts_are_limited_per_hour(self):
        now = 0
        for _ in range(5):
            self.live = FakeProcess()
            self.step(now)
            self.end(CRASH)
            self.step(now + 5)
            now += 10
        self.assertEqual(self.run_task.call_count, lhm_watch.RESTART_LIMIT)
        self.live = FakeProcess()
        self.step(now + 3600)
        self.end(CRASH)
        self.step(now + 3605)
        self.assertEqual(self.run_task.call_count, lhm_watch.RESTART_LIMIT + 1)

    def test_no_lhm_sensor_selected_means_no_restart(self):
        self.step(0, needed=False)
        self.end(CRASH)
        self.step(5, needed=False)
        self.run_task.assert_not_called()
        self.notify.assert_not_called()

    def test_never_started_lhm_is_mentioned_once(self):
        self.live = None
        for now in range(0, 300, 5):
            self.step(now)
        self.notify.assert_called_once()
        self.assertNotIn("tray icon", self.notify.call_args[0][1])

    def test_readings_from_a_renamed_lhm_need_no_notice(self):
        self.live = None
        for now in range(0, 300, 5):
            self.step(now, has_readings=True)
        self.notify.assert_not_called()

    def test_exit_code_of_a_real_process(self):
        child = subprocess.Popen([sys.executable, "-c", "import sys; sys.stdin.read(); sys.exit(7)"],
                                 stdin=subprocess.PIPE)
        proc = lhm_watch.LhmProcess(child.pid, "")
        self.assertTrue(proc.running())
        child.stdin.close()
        child.wait(20)
        self.assertFalse(proc.running())
        self.assertEqual(proc.exit_code(), 7)
        proc.close()

    def test_task_path_match(self):
        self.assertTrue(lhm_watch._same_file('"%s"' % EXE.upper(), EXE))
        self.assertFalse(lhm_watch._same_file(EXE, r"C:\Other\LibreHardwareMonitor.exe"))
        self.assertFalse(lhm_watch._same_file("", ""))


class LostReadings(unittest.TestCase):
    CONFIG = {"metrics": [
        {"id": 1, "name": "CPU", "unit": "%", "source": "psutil", "psutil_method": "cpu_percent"},
        {"id": 5, "name": "GPUT", "unit": "C", "source": "wmi", "wmi_identifier": "/gpu/0"}]}

    def collect(self, now, snapshot, last_good):
        with mock.patch.object(core.time, "monotonic", return_value=now):
            payload, values, _fresh, last_good, _stale = core.collect_metrics(
                self.CONFIG, snapshot, last_good)
        return {m["id"]: m["value"] for m in payload["metrics"]}, values, last_good

    def test_a_short_gap_repeats_the_value_and_a_long_one_drops_it(self):
        snapshot = core.Snapshot({"/gpu/0": 43.0}, is_rest=False)
        sent, _values, good = self.collect(100, snapshot, {})
        self.assertEqual(sent[5], 43)
        sent, _values, good = self.collect(100 + core.LOST_AFTER_S - 1, None, good)
        self.assertEqual(sent[5], 43)
        sent, values, good = self.collect(100 + core.LOST_AFTER_S, None, good)
        self.assertEqual(list(sent), [1])
        self.assertIsNone(values[5])
        sent, _values, good = self.collect(200, snapshot, good)
        self.assertEqual(sent[5], 43)

    def test_a_sensor_never_read_is_not_sent_as_zero(self):
        sent, _values, _good = self.collect(100, None, {})
        self.assertEqual(list(sent), [1])

    def test_a_sensor_missing_from_rest_is_dropped_too(self):
        good = {}
        for snap, value in (({"/gpu/0": "43,0 °C"}, 43), ({"/gpu/0": "0 °C"}, 0)):
            sent, _values, good = self.collect(100, core.Snapshot(snap, is_rest=True), good)
            self.assertEqual(sent[5], value)
        for snap in ({}, {"/gpu/0": ""}, {"/gpu/0": "-"}):
            sent, _values, good = self.collect(100 + core.LOST_AFTER_S, core.Snapshot(snap, is_rest=True), good)
            self.assertEqual(list(sent), [1])


if __name__ == "__main__":
    unittest.main()
