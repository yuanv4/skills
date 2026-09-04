"""Pure JSON comparison helpers for blueprint history diffs."""

from __future__ import annotations

import json
from typing import Any, Iterable, Optional


_ASSET_COLLECTIONS = (
    ("variable", "variables", ("name",), ()),
    ("component", "components", ("name",), ()),
    ("graph", "graphs", ("kind", "name"), ("nodes", "links", "local_variables")),
    ("widget", "widget_tree", ("name",), ()),
    ("binding", "bindings", ("object", "property"), ()),
    ("animation", "animations", ("name",), ()),
    ("enum_value", "values", ("name",), ()),
    ("struct_field", "fields", ("name",), ()),
)


def _value(entity: Any, name: str) -> Any:
    return entity.get(name) if isinstance(entity, dict) else None


def _json_value(value: Any) -> str:
    return json.dumps(value, sort_keys=True, ensure_ascii=False, separators=(",", ":"))


def entity_key(entity: dict, fallback_fields: list[str]) -> str:
    identifier = _value(entity, "id")
    if identifier is not None and str(identifier).strip():
        return f"id:{identifier}"
    parts = []
    for field in fallback_fields:
        value = _value(entity, field)
        parts.append("" if value is None else str(value))
    return "field:" + "|".join(parts)


def entity_map(items: Any, fallback_fields: list[str]) -> dict[str, dict]:
    result: dict[str, dict] = {}
    for item in items or []:
        if not isinstance(item, dict):
            continue
        key = entity_key(item, fallback_fields)
        original = key
        suffix = 1
        while key in result:
            key = f"{original}#{suffix}"
            suffix += 1
        result[key] = item
    return result


def field_changes(before: Optional[dict], after: Optional[dict], ignored: Iterable[str] = ()) -> list[dict]:
    names = set((before or {}).keys()) | set((after or {}).keys())
    changes = []
    ignored_set = set(ignored)
    for name in sorted(names):
        if name in ignored_set:
            continue
        before_value = _value(before, name)
        after_value = _value(after, name)
        if _json_value(before_value) != _json_value(after_value):
            changes.append({"field": name, "before": before_value, "after": after_value})
    return changes


def compare_collection(changes: list[dict], scope: str, before_items: Any, after_items: Any, fallback: list[str], ignored: Iterable[str] = ()) -> tuple[dict, dict]:
    before_map = entity_map(before_items, fallback)
    after_map = entity_map(after_items, fallback)
    for key in sorted(set(before_map) | set(after_map)):
        before = before_map.get(key)
        after = after_map.get(key)
        if before is None:
            changes.append({"scope": scope, "kind": "added", "key": key, "before": None, "after": after, "fields": []})
        elif after is None:
            changes.append({"scope": scope, "kind": "removed", "key": key, "before": before, "after": None, "fields": []})
        else:
            fields = field_changes(before, after, ignored)
            if fields:
                changes.append({"scope": scope, "kind": "modified", "key": key, "before": None, "after": None, "fields": fields})
    return before_map, after_map


def _compare_graph_contents(changes: list[dict], graphs_before: dict[str, dict], graphs_after: dict[str, dict]) -> None:
    for graph_key in sorted(set(graphs_before) & set(graphs_after)):
        base_graph, head_graph = graphs_before[graph_key], graphs_after[graph_key]
        nodes_before, nodes_after = compare_collection(changes, f"graph_node:{graph_key}", base_graph.get("nodes"), head_graph.get("nodes"), ["node_class_path", "title"], ("pins",))
        compare_collection(changes, f"graph_local:{graph_key}", base_graph.get("local_variables"), head_graph.get("local_variables"), ["name"])
        compare_collection(changes, f"graph_link:{graph_key}", base_graph.get("links"), head_graph.get("links"), ["from_node", "from_pin", "to_node", "to_pin"])
        for node_key in sorted(set(nodes_before) & set(nodes_after)):
            compare_collection(changes, f"graph_pin:{graph_key}/{node_key}", nodes_before[node_key].get("pins"), nodes_after[node_key].get("pins"), ["direction", "name"])


def compare_asset_documents(target: str, base: dict, head: dict) -> list[dict]:
    changes: list[dict] = []
    ignored_asset = ("variables", "components", "graphs", "widget_tree", "bindings", "animations", "values", "fields")
    asset_fields = field_changes(base, head, ignored_asset)
    if asset_fields:
        changes.append({"scope": "asset", "kind": "modified", "key": target, "before": None, "after": None, "fields": asset_fields})
    graphs_before: dict[str, dict] = {}
    graphs_after: dict[str, dict] = {}
    for scope, field, fallback, ignored in _ASSET_COLLECTIONS:
        before_items, after_items = compare_collection(changes, scope, base.get(field), head.get(field), list(fallback), ignored)
        if scope == "graph":
            graphs_before, graphs_after = before_items, after_items
    _compare_graph_contents(changes, graphs_before, graphs_after)
    return changes
