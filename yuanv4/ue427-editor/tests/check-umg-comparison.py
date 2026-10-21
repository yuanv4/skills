"""Run against a NEW real 3-widget Canvas fixture reader report, not a hand-made success oracle.
python tests/check-umg-comparison.py <reader-report.json> <new-evidence-directory>
"""
import copy
import importlib.util
import json
import sys
from pathlib import Path


def main():
    before = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8-sig"))
    out = Path(sys.argv[2])
    out.mkdir(exist_ok=False)
    script = Path(__file__).resolve().parents[1] / "scripts" / "compare-umg.py"
    spec = importlib.util.spec_from_file_location("compare_umg", script)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    plan = {"schema": "ue427-umg-compare-plan-v1", "protected_groups": {"SkillRoot": ["SkillText", "SkillOther"]}}
    cases = []

    def check(name, after, expected, case_plan=None):
        diff = module.compare(before, after, case_plan or plan)
        assert bool(diff) is not expected, (name, diff)
        cases.append({"case": name, "expected_equal": expected, "differences": diff})
        (out / (name + ".json")).write_text(json.dumps(after, indent=2), encoding="utf-8")

    check("identity", copy.deepcopy(before), True)
    a = copy.deepcopy(before)
    a["umg"]["generated_widget_properties"][0]["name"] = "WrongBinding"
    check("generated-binding-changed", a, False)
    a = copy.deepcopy(before)
    a["umg"]["editor_bindings"].append({"object_name": "SkillText", "property_name": "Text", "function_name": "Changed"})
    check("property-binding-added", a, False)
    a = copy.deepcopy(before)
    layout = a["umg"]["widgets"][1]["slot"]["values"]["LayoutData"]
    assert "Left=12.000000" in layout["value"]
    layout["value"] = layout["value"].replace("Left=12.000000", "Left=13.000000")
    check("slot-layout-changed", a, False)
    a = copy.deepcopy(before)
    a["umg"]["widgets"][1]["display"]["Text"]["value"] = "Changed"
    check("display-changed", a, False)
    a = copy.deepcopy(before)
    a["umg"]["widgets"][1]["is_variable"] = False
    check("is-variable-changed", a, False)
    # Stable ZOrder ties expose slot index leaf order. Allow only child edge reordering;
    # class/bindings/layout invariants still apply and paint order must independently fail.
    a = copy.deepcopy(before)
    for w in a["umg"]["widgets"][1:]:
        w["slot"]["z_order"] = 3
        w["slot"]["values"]["ZOrder"]["value"] = "3"
    tied = copy.deepcopy(a)
    tied["umg"]["widgets"][0]["children"].reverse()
    tied_plan = dict(plan, allow_structure={"SkillRoot": ["children"]})
    diff = module.compare(a, tied, tied_plan)
    assert any(d["field"] == "potential_paint_leaf_order" for d in diff), diff
    cases.append({"case": "leaf-order-with-allowed-structural-change", "differences": diff})
    # A declared grouping addition can pass while every original slot value remains fixed.
    a = copy.deepcopy(before)
    root, text, other = a["umg"]["widgets"]
    group = copy.deepcopy(root)
    group["name"] = "DeclaredGroup"
    group["path"] = root["path"].rsplit(".", 1)[0] + ".DeclaredGroup"
    group["panel_parent"] = root["path"]
    group["children"] = [text["path"]]
    group["slot"] = copy.deepcopy(text["slot"])
    group["slot"]["content"] = group["path"]
    group["slot"]["path"] += "_group"
    root["children"][0] = group["path"]
    text["panel_parent"] = group["path"]
    text["slot"]["parent"] = group["path"]
    text["slot"]["path"] += "_moved"
    a["umg"]["widgets"].append(group)
    group_plan = dict(plan, allow_structure={"SkillRoot": ["children"], "SkillText": ["panel_parent", "slot.parent", "slot.path"]}, added_widgets=[group])
    check("predeclared-group", a, True, group_plan)
    bad_plan = dict(group_plan, protected_groups={"SkillRoot": ["SkillOther"]})
    check("protected-group-fails", a, False, bad_plan)
    # Invalid/unsupported structures must reject rather than produce false equivalence.
    for name, mutate in [("unsupported-panel", lambda v: v["umg"]["widgets"][0].update({"class": "/Script/UMG.Overlay"})),
                         ("missing-completeness", lambda v: v.update({"requested_scope_complete": False}))]:
        a = copy.deepcopy(before)
        mutate(a)
        try:
            module.compare(before, a, plan)
        except ValueError as exc:
            cases.append({"case": name, "rejected": str(exc)})
        else:
            raise AssertionError(name)
    (out / "results.json").write_text(json.dumps({"status": "ok", "cases": cases}, indent=2), encoding="utf-8")
    print("UMG comparison cases passed:", len(cases))


if __name__ == "__main__":
    main()
