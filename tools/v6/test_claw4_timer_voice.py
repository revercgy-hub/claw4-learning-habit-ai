import importlib.util
from datetime import datetime, timezone, timedelta
from pathlib import Path
import unittest


MODULE_PATH = (
    Path(__file__).resolve().parents[2]
    / "deploy"
    / "v6"
    / "xiaozhi-nas"
    / "claw4_timer_voice.py"
)
SPEC = importlib.util.spec_from_file_location("claw4_timer_voice", MODULE_PATH)
timer_voice = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(timer_voice)


class ClassifyTests(unittest.TestCase):
    def test_focus_start_and_control(self):
        self.assertEqual(timer_voice.classify("开始25分钟番茄钟"), {"action": 0, "minutes": 25})
        self.assertEqual(timer_voice.classify("开始番茄钟"), {"action": 0, "minutes": 25})
        self.assertEqual(timer_voice.classify("开始一百二十分钟的番茄钟"), {"action": 0, "minutes": 120})
        self.assertEqual(timer_voice.classify("暂停番茄钟"), {"action": 1})
        self.assertEqual(timer_voice.classify("继续番茄钟"), {"action": 2})
        self.assertEqual(timer_voice.classify("取消番茄钟"), {"action": 3})
        self.assertEqual(timer_voice.classify("番茄钟还剩多久"), {"action": 6})

    def test_timer_homophone_only_matches_full_commands(self):
        self.assertEqual(timer_voice.classify("开始一分钟番茄中。"), {"action": 0, "minutes": 1})
        self.assertEqual(timer_voice.classify("暂停番茄中"), {"action": 1})
        self.assertIsNone(timer_voice.classify("番茄中含有维生素吗"))
        self.assertIsNone(timer_voice.classify("不要开始一分钟番茄中"))

    def test_alarm_explicit_time_and_half(self):
        self.assertEqual(
            timer_voice.classify("设置明天早上七点的闹钟"),
            {"action": 4, "hour": 7, "minute": 0, "day_offset": 1},
        )
        self.assertEqual(
            timer_voice.classify("明早七点半叫我"),
            {"action": 4, "hour": 7, "minute": 30, "day_offset": 1},
        )
        self.assertEqual(
            timer_voice.classify("设一个明早七点的闹钟"),
            {"action": 4, "hour": 7, "minute": 0, "day_offset": 1},
        )
        self.assertEqual(
            timer_voice.classify("今晚8点15分叫我"),
            {"action": 4, "hour": 20, "minute": 15, "day_offset": 0},
        )
        self.assertEqual(timer_voice.classify("取消闹钟"), {"action": 5})

    def test_clarifies_invalid_or_ambiguous_targeted_requests(self):
        self.assertIn("clarify", timer_voice.classify("开始121分钟番茄钟"))
        self.assertIn("clarify", timer_voice.classify("设置明天七点的闹钟"))
        self.assertIn("clarify", timer_voice.classify("设置明早二十五点的闹钟"))
        self.assertIn("clarify", timer_voice.classify("取消明天的闹钟"))
        self.assertEqual(
            timer_voice.reply(timer_voice.classify("开始121分钟番茄钟"), None),
            "番茄钟时长请说1到120分钟。",
        )

    def test_unrelated_queries_are_not_routed(self):
        for query in ("帮我安排今天的学习计划", "明天七点有数学课", "我想吃番茄", "暂停一下"):
            self.assertIsNone(timer_voice.classify(query), query)


class ReplyTests(unittest.TestCase):
    def test_fixed_reply_after_verified_success(self):
        self.assertEqual(timer_voice.reply({"action": 0}, {"status": "ok"}), "番茄钟已开始。")
        self.assertEqual(
            timer_voice.reply(
                {"action": 4, "hour": 7, "minute": 5},
                {"status": "ok", "alarm_hour": 7, "alarm_minute": 5},
            ),
            "闹钟已设置为07:05。",
        )
        self.assertIn(
            "尚未确认",
            timer_voice.reply(
                {"action": 4, "hour": 8, "minute": 5},
                {"status": "ok", "alarm_hour": 7, "alarm_minute": 5},
            ),
        )
        self.assertEqual(
            timer_voice.reply({"action": 6}, {"status": "ok", "remaining_seconds": 61}),
            "番茄钟还剩2分钟。",
        )

    def test_busy_focus_reports_existing_timer_instead_of_starting_a_new_one(self):
        request = {"action": 0, "minutes": 1}
        self.assertEqual(
            timer_voice.reply(request, {"status": "busy", "remaining_seconds": 61}),
            "已有番茄钟，还剩1分1秒。请先取消旧计时，再开始新的。",
        )
        for value in (None, True, 0, 7201):
            self.assertEqual(
                timer_voice.reply(request, {"status": "busy", "remaining_seconds": value}),
                "已有番茄钟。请先取消旧计时，再开始新的。",
            )

    def test_errors_and_malformed_results_never_claim_success(self):
        self.assertIn("尚未确认", timer_voice.reply({"action": 0}, None))
        self.assertIn("尚未确认", timer_voice.reply({"action": 0}, {"status": "unexpected", "message": "OK"}))
        self.assertIn("没有正在运行", timer_voice.reply({"action": 6}, {"status": "inactive"}))
        self.assertIn("尚未确认", timer_voice.reply({"action": 4}, {"status": "ok", "alarm_hour": "7", "alarm_minute": 0}))


class AlarmDialogueTests(unittest.TestCase):
    def test_answer_only_the_requested_day_part(self):
        dialog = timer_voice.AlarmDialogue()
        dialog.classify("设置明天七点半的闹钟", now=10)
        self.assertEqual(dialog.classify("晚上", now=11),
                         {"action": 4, "hour": 19, "minute": 30, "day_offset": 1})
        self.assertIsNone(dialog.classify("上午", now=12))
        dialog.classify("设个闹钟", now=20)
        dialog.classify("今天7：15", now=21)
        self.assertEqual(dialog.classify("早上", now=22),
                         {"action": 4, "hour": 7, "minute": 15, "day_offset": 0})

    def test_day_part_cannot_reuse_invalid_or_stale_time(self):
        for interrupt in ("算了", "今天学什么", None):
            dialog = timer_voice.AlarmDialogue()
            dialog.classify("明天七点叫我", now=10)
            if interrupt is not None:
                dialog.classify(interrupt, now=11)
            self.assertIsNone(dialog.classify("晚上", now=35 if interrupt is None else 12))
        dialog.classify("设明天7:88的闹钟", now=40)
        self.assertIsNone(dialog.classify("晚上", now=41))

    def test_explicit_request_and_followup(self):
        dialog = timer_voice.AlarmDialogue()
        self.assertIn("clarify", dialog.classify("帮我设个闹钟", now=10))
        self.assertEqual(dialog.classify("明天早上七点半", now=15),
                         {"action": 4, "hour": 7, "minute": 30, "day_offset": 1})
        self.assertIsNone(dialog.classify("明天早上七点半", now=16))
        self.assertEqual(dialog.classify("给我定个明早七点半的闹钟", now=17),
                         {"action": 4, "hour": 7, "minute": 30, "day_offset": 1})
        self.assertEqual(dialog.classify("请帮我设置明天早上7：30的闹钟", now=18),
                         {"action": 4, "hour": 7, "minute": 30, "day_offset": 1})
        self.assertEqual(dialog.classify("设置明天19:30的闹钟", now=19),
                         {"action": 4, "hour": 19, "minute": 30, "day_offset": 1})
        self.assertEqual(dialog.classify("设置明天19点30分的闹钟", now=20),
                         {"action": 4, "hour": 19, "minute": 30, "day_offset": 1})
        self.assertEqual(dialog.classify("设置明天0点30分的闹钟", now=21),
                         {"action": 4, "hour": 0, "minute": 30, "day_offset": 1})
        self.assertIn("clarify", dialog.classify("设置明天七点的闹钟", now=22))
        self.assertEqual(dialog.classify("明天早上七点的闹钟", now=23),
                         {"action": 4, "hour": 7, "minute": 0, "day_offset": 1})

    def test_pending_expires_or_changes_topic(self):
        a, b = timer_voice.AlarmDialogue(), timer_voice.AlarmDialogue()
        a.classify("设置一个闹钟", now=10)
        self.assertIsNone(b.classify("明早七点", now=12))
        self.assertIsNone(a.classify("明早七点", now=36))
        a.classify("设置一个闹钟", now=40)
        self.assertIsNone(a.classify("今天学什么", now=41))
        self.assertIsNone(a.classify("明早七点", now=42))
        a.classify("设置一个闹钟", now=50)
        self.assertIn("不设置", a.classify("算了", now=51)["clarify"])
        self.assertIsNone(a.classify("明早七点", now=52))
        a.classify("设置一个闹钟", now=60)
        a.cancel()  # Connection cancels this state when learning_request is recognized.
        self.assertIsNone(a.classify("明早七点", now=61))

    def test_spoken_minutes_and_missing_date(self):
        dialog = timer_voice.AlarmDialogue()
        expected = {"action": 4, "hour": 7, "minute": 40, "day_offset": 1}
        for text in ("设置7点40的闹钟", "设置了7点40的闹钟。", "帮我定个七点四十的闹钟", "设置7:40的闹钟"):
            with self.subTest(text=text):
                self.assertIn("日期和时段", dialog.classify(text, now=1)["clarify"])
                self.assertEqual(dialog.classify("明天早上", now=2), expected)
                self.assertIsNone(dialog.classify("明天早上", now=3))
        self.assertEqual(dialog.classify("明天早上七点四十叫我"), expected)
        dialog.classify("设置个闹钟", now=10)
        self.assertIn("日期和时段", dialog.classify("7点40", now=11)["clarify"])
        self.assertIn("今天还是明天", dialog.classify("晚上", now=12)["clarify"])
        self.assertEqual(dialog.classify("今天", now=13), dict(expected, hour=19, day_offset=0))

    def test_partial_clock_never_schedules_without_confirmation(self):
        dialog = timer_voice.AlarmDialogue()
        dialog.classify("设置19:40的闹钟", now=0)
        self.assertIsNone(dialog.classify("明天", now=26))
        dialog.classify("设置七点四十的闹钟", now=30)
        self.assertIn("不设置", dialog.classify("算了", now=31)["clarify"])
        self.assertIsNone(dialog.classify("明早", now=32))
        self.assertIsNone(dialog.classify("7点40", now=33))
        for text in ("不要设七点四十的闹钟", "每天早上7点40叫我", "设置一个7点60的闹钟"):
            result = dialog.classify(text)
            self.assertFalse(result and result.get("action") == 4)

    def test_relative_alarm_ceil_and_rollover(self):
        tz = timezone(timedelta(hours=8))
        dialog = timer_voice.AlarmDialogue(clock=lambda: datetime(2026, 11, 19, 20, 24, 12, tzinfo=tz))
        expected = {"action": 4, "hour": 20, "minute": 30, "day_offset": 0}
        self.assertEqual(dialog.classify("设置一个闹钟，5分钟后响。"), expected)
        self.assertEqual(dialog.classify("设置一个五分钟后的闹钟"), expected)
        self.assertEqual(dialog.classify("五分钟后叫我"), expected)
        self.assertIsNone(dialog.classify("五分钟后"))
        dialog.classify("帮我设个闹钟", now=10)
        self.assertEqual(dialog.classify("五分钟后", now=11), expected)
        late = timer_voice.AlarmDialogue(clock=lambda: datetime(2026, 11, 19, 23, 59, 30, tzinfo=tz))
        self.assertEqual(late.classify("定一个一分钟后的闹钟"),
                         {"action": 4, "hour": 0, "minute": 1, "day_offset": 1})

    def test_duration_alarm_without_after_and_with_repeated_particle(self):
        tz = timezone(timedelta(hours=8))
        dialog = timer_voice.AlarmDialogue(clock=lambda: datetime(2026, 12, 1, 23, 59, 30, tzinfo=tz))
        expected = {"action": 4, "hour": 0, "minute": 1, "day_offset": 1}
        for query in ("设置一个1分钟的的闹钟", "设置一个一分钟的闹钟。", "帮我定个1分钟闹钟",
                      "设置一个一分钟的等闹钟"):
            with self.subTest(query=query):
                self.assertEqual(dialog.classify(query), expected)
        for query in ("设置一个0分钟的闹钟", "设置一个121分钟的的闹钟"):
            self.assertIn("clarify", dialog.classify(query))
        for query in ("一分钟", "不要设置一个一分钟的闹钟", "一分钟的闹钟响了", "一分钟等闹钟", "每天设置一个一分钟的闹钟"):
            self.assertIsNone(dialog.classify(query))

    def test_no_alarm_on_negation_question_recurrence(self):
        dialog = timer_voice.AlarmDialogue()
        for query in ("不要设置闹钟", "能不能设置闹钟", "每天早上七点叫我", "设置一个闹钟每天七点响", "设置一个一百二十一分钟后的闹钟"):
            result = dialog.classify(query)
            self.assertFalse(result and result.get("action") == 4, query)
        self.assertEqual(timer_voice.reply({"action": 4, "hour": 7, "minute": 0},
                                           {"status": "ok", "alarm_hour": 8, "alarm_minute": 0}),
                         "设备结果尚未确认，暂不能报告闹钟已设置。")
        self.assertIn("先取消旧闹钟", timer_voice.reply({"action": 4}, {"status": "busy"}))


if __name__ == "__main__":
    unittest.main()
