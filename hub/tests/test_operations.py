"""Operations layer: determinism, refusals, confirmation, journal chain."""

from __future__ import annotations

import unittest
from dataclasses import replace

from pocket_hub.devices import SimulatedSource
from pocket_hub.operations import (
    APP_SLOT_SIZE,
    BACKUP_MAX_AGE_S,
    FLASH_SIZE,
    PLAN_TTL_S,
    Journal,
    OperationRequest,
    OperationsService,
    Refused,
    build_plan,
)

NOW = 1_800_000_000.0
IMG = "a" * 64
BAK = "b" * 64


def flash_req(**changes: object) -> OperationRequest:
    req = OperationRequest(
        kind="flash_app",
        device_id="sim-x4pro-1",
        image_sha256=IMG,
        image_size=5_738_624,
        backup_sha256=BAK,
        backup_taken_at=int(NOW) - 3600,
    )
    return replace(req, **changes)  # type: ignore[arg-type]


class FakeClock:
    def __init__(self, now: float = NOW) -> None:
        self.now = now

    def __call__(self) -> float:
        return self.now


def service(scenario: str = "x4pro") -> tuple[OperationsService, FakeClock, SimulatedSource]:
    clock = FakeClock()
    source = SimulatedSource(scenario)
    return OperationsService(source=source, clock=clock), clock, source


class PlanTests(unittest.TestCase):
    def setUp(self) -> None:
        self.device = SimulatedSource("x4pro").find("sim-x4pro-1")

    def test_same_inputs_same_plan(self) -> None:
        a = build_plan(flash_req(), self.device, NOW)
        b = build_plan(flash_req(), self.device, NOW + 120)  # the clock is not in the id
        self.assertEqual(a.id, b.id)
        self.assertEqual(a.phrase, b.phrase)
        self.assertEqual(a.to_json(), b.to_json())

    def test_any_input_change_changes_id_and_phrase(self) -> None:
        base = build_plan(flash_req(), self.device, NOW)
        for change in (
            {"image_sha256": "c" * 64},
            {"image_size": 5_738_625},
            {"backup_sha256": "d" * 64},
            {"backup_taken_at": int(NOW) - 3599},
        ):
            other = build_plan(flash_req(**change), self.device, NOW)
            self.assertNotEqual(base.id, other.id, change)
            self.assertNotEqual(base.phrase, other.phrase, change)

    def test_phrase_names_action_and_target(self) -> None:
        plan = build_plan(flash_req(), self.device, NOW)
        verb, target, short = plan.phrase.split(" ")
        self.assertEqual((verb, target), ("flash", "sim-x4pro-1"))
        self.assertEqual(short, plan.id[:4])
        self.assertLessEqual(len(plan.phrase), 24)

    def test_flash_writes_only_app0(self) -> None:
        steps = " ".join(build_plan(flash_req(), self.device, NOW).steps)
        self.assertIn("at 0x10000 only", steps)

    def test_refusals(self) -> None:
        cases = {
            "unknown_operation": [flash_req(kind="erase"), flash_req(kind="efuse_burn"), flash_req(kind="")],
            "bad_image": [
                flash_req(image_sha256="A" * 64),
                flash_req(image_sha256="a" * 63),
                flash_req(image_size=0),
                flash_req(image_size=APP_SLOT_SIZE + 1),
                flash_req(kind="restore", image_size=FLASH_SIZE - 1),
            ],
            "backup_required": [
                flash_req(backup_sha256=""),
                flash_req(backup_taken_at=0),
                flash_req(backup_taken_at=int(NOW) + 60),
            ],
            "backup_too_old": [flash_req(backup_taken_at=int(NOW) - BACKUP_MAX_AGE_S - 1)],
            "no_device": [flash_req(device_id="sim-x4pro-9")],
        }
        for code, reqs in cases.items():
            for req in reqs:
                with self.subTest(code=code, req=req), self.assertRaises(Refused) as ctx:
                    build_plan(req, SimulatedSource("x4pro").find(req.device_id), NOW)
                self.assertEqual(ctx.exception.code, code)

    def test_backup_takes_no_image(self) -> None:
        req = OperationRequest(kind="backup", device_id="sim-x4pro-1", image_sha256=IMG)
        with self.assertRaises(Refused):
            build_plan(req, self.device, NOW)
        ok = build_plan(OperationRequest(kind="backup", device_id="sim-x4pro-1"), self.device, NOW)
        self.assertTrue(ok.phrase.startswith("backup sim-x4pro-1 "))

    def test_restore_is_whole_flash(self) -> None:
        plan = build_plan(flash_req(kind="restore", image_size=FLASH_SIZE), self.device, NOW)
        self.assertTrue(plan.phrase.startswith("restore "))

    def test_busy_port_refused(self) -> None:
        busy = SimulatedSource("busy").find("sim-x4pro-1")
        with self.assertRaises(Refused) as ctx:
            build_plan(OperationRequest(kind="backup", device_id="sim-x4pro-1"), busy, NOW)
        self.assertEqual(ctx.exception.code, "port_busy")

    def test_from_json_is_strict(self) -> None:
        for bad in ({"kind": "backup", "offset": 0}, {"kind": 3}, {"image_size": "1"}, {"image_size": True}):
            with self.subTest(bad=bad), self.assertRaises(Refused):
                OperationRequest.from_json(bad)


class ServiceTests(unittest.TestCase):
    def test_full_flow_ends_in_dry_run(self) -> None:
        ops, _, _ = service()
        plan, expires = ops.plan(flash_req())
        self.assertEqual(expires, NOW + PLAN_TTL_S)
        ops.confirm(plan.id, f"  {plan.phrase} ")
        result = ops.execute(plan.id)
        self.assertFalse(result.executed)
        self.assertEqual(result.code, "hardware_disabled")
        self.assertIn("disabled", result.message)
        self.assertEqual(result.would_run, plan.steps)
        events = [e["event"] for e in ops.journal.entries()]
        self.assertEqual(events, ["planned", "confirmed", "dry_run"])

    def test_execute_needs_exact_phrase(self) -> None:
        ops, _, _ = service()
        plan, _ = ops.plan(flash_req())
        for wrong in ("", plan.phrase.upper(), plan.phrase[:-1], "yes"):
            with self.subTest(wrong=wrong), self.assertRaises(Refused) as ctx:
                ops.confirm(plan.id, wrong)
            self.assertEqual(ctx.exception.code, "wrong_phrase")
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "not_confirmed")

    def test_plan_expires(self) -> None:
        ops, clock, _ = service()
        plan, _ = ops.plan(flash_req())
        ops.confirm(plan.id, plan.phrase)
        clock.now += PLAN_TTL_S
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "plan_expired")

    def test_plan_is_single_use(self) -> None:
        ops, _, _ = service()
        plan, _ = ops.plan(OperationRequest(kind="backup", device_id="sim-x4pro-1"))
        ops.confirm(plan.id, plan.phrase)
        ops.execute(plan.id)
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "unknown_plan")

    def test_device_gone_at_execution(self) -> None:
        ops, _, source = service()
        plan, _ = ops.plan(flash_req())
        ops.confirm(plan.id, plan.phrase)
        source.set_scenario("none")
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "no_device")

    def test_device_changed_at_execution(self) -> None:
        ops, _, source = service()
        plan, _ = ops.plan(OperationRequest(kind="backup", device_id="sim-x4pro-1"))
        ops.confirm(plan.id, plan.phrase)
        device = source.find("sim-x4pro-1")
        assert device is not None
        moved = replace(device, port="SIM7")  # same id, another port: the plan no longer matches
        source.find = lambda _id: moved  # type: ignore[method-assign,assignment]
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "device_changed")

    def test_backup_aged_between_plan_and_execution(self) -> None:
        ops, clock, _ = service()
        plan, _ = ops.plan(flash_req(backup_taken_at=int(NOW) - BACKUP_MAX_AGE_S + 10))
        ops.confirm(plan.id, plan.phrase)
        clock.now += 20
        with self.assertRaises(Refused) as ctx:
            ops.execute(plan.id)
        self.assertEqual(ctx.exception.code, "backup_too_old")

    def test_every_refusal_is_journaled_and_chain_verifies(self) -> None:
        ops, _, _ = service()
        with self.assertRaises(Refused):
            ops.plan(flash_req(kind="erase"))
        plan, _ = ops.plan(flash_req())
        with self.assertRaises(Refused):
            ops.confirm(plan.id, "nope")
        with self.assertRaises(Refused):
            ops.execute("0" * 64)
        entries = ops.journal.entries()
        self.assertEqual(
            [(e["event"], e["code"]) for e in entries],
            [
                ("refused", "unknown_operation"),
                ("planned", "ok"),
                ("refused", "wrong_phrase"),
                ("refused", "unknown_plan"),
            ],
        )
        self.assertTrue(Journal.verify(entries))

    def test_tampered_journal_fails_verification(self) -> None:
        ops, _, _ = service()
        ops.plan(OperationRequest(kind="backup", device_id="sim-x4pro-1"))
        ops.plan(flash_req())
        entries = ops.journal.entries()
        entries[0]["detail"] = "something else"
        self.assertFalse(Journal.verify(entries))
        entries = ops.journal.entries()
        del entries[0]
        self.assertFalse(Journal.verify(entries))


if __name__ == "__main__":
    unittest.main()
