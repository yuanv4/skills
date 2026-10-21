"""Compare v2 reader reports without touching UE assets (Python 3.7+).
Plan is declared before a tree edit; see references/blueprint-umg.md.
"""
import argparse
import hashlib
import json
import sys

SCHEMA = "ue427-blueprint-readonly-v2"
ALLOWED = {"children", "panel_parent", "slot.parent", "slot.content", "slot.path"}
LEAVES = {"/Script/UMG.TextBlock", "/Script/UMG.Image", "/Script/UMG.ProgressBar"}


def fingerprint(path):
    with open(path, "rb") as stream:
        return hashlib.sha256(stream.read()).hexdigest()


def field(widget, key):
    value = widget
    for part in key.split("."):
        value = value[part]
    return value


def tree(report):
    if (report.get("schema") != SCHEMA or report.get("status") != "ok" or
            report.get("errors") != [] or report.get("requested_scope_complete") is not True):
        raise ValueError("Need complete successful v2 reader reports")
    u = report["umg"]
    if not u["applicable"] or not u["tree_available"] or not u["generated_class_available"]:
        raise ValueError("UMG tree/generated class unavailable")
    widgets = {w["name"]: w for w in u["widgets"]}
    paths = {w["path"]: w for w in u["widgets"]}
    if len(widgets) != len(u["widgets"]) or len(paths) != len(widgets):
        raise ValueError("Duplicate widget names/paths")
    visited, leaves, descendants = set(), [], {}

    def walk(path, parent):
        if path in visited or path not in paths:
            raise ValueError("Cycle/duplicate/missing child: " + path)
        w = paths[path]
        visited.add(path)
        if w["panel_parent"] != parent:
            raise ValueError("Inconsistent panel parent: " + w["name"])
        slot = w["slot"]
        if not slot["values_supported"]:
            raise ValueError("Unsupported slot: " + w["name"])
        if parent:
            if (not slot["present"] or slot["parent"] != parent or slot["content"] != path or
                    slot["class"] != "/Script/UMG.CanvasPanelSlot"):
                raise ValueError("Inconsistent/unsupported Canvas edge: " + w["name"])
            if not all(slot["values"].get(k, {}).get("supported") is True
                       for k in ("LayoutData", "bAutoSize", "ZOrder")):
                raise ValueError("Incomplete Canvas values")
            if int(slot["values"]["ZOrder"]["value"]) != slot["z_order"]:
                raise ValueError("Inconsistent ZOrder encoding")
        elif slot["present"]:
            raise ValueError("Root unexpectedly has slot")
        child_paths = w["children"]
        if w["is_panel"]:
            if w["class"] != "/Script/UMG.CanvasPanel":
                raise ValueError("Unsupported paint panel: " + w["class"])
            if not child_paths:
                raise ValueError("Empty Canvas paint semantics unsupported")
            # SConstraintCanvas stable-sorts slots by ZOrder; ties retain slot index.
            child_paths = sorted(enumerate(child_paths),
                                 key=lambda v: (paths[v[1]]["slot"]["z_order"], v[0]))
            child_paths = [v[1] for v in child_paths]
        else:
            if child_paths or w["class"] not in LEAVES:
                raise ValueError("Unsupported leaf/custom/foreign tree: " + w["class"])
            leaves.append(w["name"])
        below = set()
        for child in child_paths:
            below.add(paths[child]["name"])
            below.update(walk(child, path))
        descendants[w["name"]] = below
        return below

    walk(u["root"], "")
    if len(visited) != len(paths):
        raise ValueError("Disconnected/named-slot widgets unsupported")
    return u, widgets, leaves, descendants


def compare(before, after, plan):
    diffs = []

    def mismatch(key, a, b):
        if a != b:
            diffs.append({"field": key, "before": a, "after": b})

    if set(plan) - {"schema", "allow_structure", "added_widgets", "protected_groups"}:
        raise ValueError("Unknown plan keys")
    if plan.get("schema") != "ue427-umg-compare-plan-v1":
        raise ValueError("Missing comparison plan schema")
    bu, bw, bl, bd = tree(before)
    au, aw, al, ad = tree(after)
    mismatch("asset", before["asset"], after["asset"])
    structural = plan.get("allow_structure", {})
    for name, keys in structural.items():
        if name not in bw or set(keys) - ALLOWED:
            raise ValueError("Unknown widget/forbidden allowed structural field: " + name)
    additions = {w["name"]: w for w in plan.get("added_widgets", [])}
    if len(additions) != len(plan.get("added_widgets", [])) or set(additions) & set(bw):
        raise ValueError("Duplicate/existing planned addition")
    mismatch("removed_widgets", [], sorted(set(bw) - set(aw)))
    mismatch("added_widget_names", sorted(additions), sorted(set(aw) - set(bw)))
    for name, spec in additions.items():
        mismatch("new_widget." + name, spec, aw.get(name))
    mismatch("umg.root", bu["root"], au["root"])
    # Everything in original widget records is invariant except individually declared edges.
    keys = ["path", "name", "class", "is_variable", "children", "panel_parent", "is_panel", "display", "display_scope",
            "slot.present", "slot.class", "slot.parent", "slot.content", "slot.path", "slot.values_supported", "slot.values"]
    for name in sorted(set(bw) & set(aw)):
        for key in keys:
            if key not in structural.get(name, []):
                mismatch(name + "." + key, field(bw[name], key), field(aw[name], key))
    for key in ("generated_widget_properties", "editor_bindings", "animation_paths_only"):
        # Generated properties are an unordered class field set; binding order is preserved.
        a, b = bu[key], au[key]
        if key == "generated_widget_properties":
            a = sorted(a, key=lambda v: v["name"])
            b = sorted(b, key=lambda v: v["name"])
        mismatch("umg." + key, a, b)
    for name, expected in plan.get("protected_groups", {}).items():
        if name not in bw or name not in aw:
            raise ValueError("Protected group missing: " + name)
        mismatch("protected_group.before." + name, sorted(expected), sorted(bd[name]))
        mismatch("protected_group.after." + name, sorted(expected), sorted(ad[name] & set(bw)))
    mismatch("potential_paint_leaf_order", bl, al)
    return diffs


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("before")
    p.add_argument("after")
    p.add_argument("plan")
    p.add_argument("output")
    args = p.parse_args()
    result = {"schema": "ue427-umg-compare-v1", "status": "error", "errors": [], "differences": [],
              "scope": "Canvas stable ZOrder + child index potential leaf order only; no full Slate, visibility, clipping, runtime or visual equivalence"}
    try:
        loaded = []
        for path in (args.before, args.after, args.plan):
            with open(path, encoding="utf-8-sig") as stream:
                loaded.append(json.load(stream))
        result["inputs"] = [{"path": path, "sha256": fingerprint(path)}
                            for path in (args.before, args.after, args.plan)]
        result["differences"] = compare(*loaded)
        result["status"] = "error" if result["differences"] else "ok"
    except (KeyError, TypeError, ValueError, OSError) as exc:
        result["errors"].append(type(exc).__name__ + ": " + str(exc))
    with open(args.output, "x", encoding="utf-8") as stream:
        json.dump(result, stream, indent=2, ensure_ascii=False)
    return 0 if result["status"] == "ok" else 1


if __name__ == "__main__":
    sys.exit(main())
