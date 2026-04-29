import json
import os
import subprocess
from pathlib import Path

import folium
import streamlit as st
from streamlit_folium import st_folium


ROOT = Path(__file__).resolve().parent
CPP_SOURCE = ROOT / "FINAL_CP_PROJECT.cpp"
DEFAULT_ENGINE = ROOT / ("smart_network.exe" if os.name == "nt" else "smart_network")
DEFAULT_NETWORK = ROOT / "city.txt"

BASE_EDGE_COLOR = "#94a3b8"
ROUTE_COLOR = "#3b82f6"
MST_COLOR = "#10b981"
BRIDGE_COLOR = "#e11d48"

BASE_MAP_MODE = "Base Map"
ROUTE_MODE = "Shortest Path (Dijkstra)"
MST_MODE = "Minimum Spanning Tree (Kruskal)"
CRITICAL_MODE = "Critical Roads (Tarjan)"


st.set_page_config(page_title="Smart Road Network", layout="wide")


def default_network_data():
    return {
        "junctions": [
            {"id": 0, "lat": 28.570800, "lon": 77.326100},
            {"id": 1, "lat": 28.567600, "lon": 77.320300},
            {"id": 2, "lat": 28.581300, "lon": 77.341900},
            {"id": 3, "lat": 28.589900, "lon": 77.358900},
            {"id": 4, "lat": 28.620800, "lon": 77.363900},
            {"id": 5, "lat": 28.535500, "lon": 77.391000},
        ],
        "edges": [
            {"u": 0, "v": 1, "dist": 2, "cost": 3},
            {"u": 0, "v": 2, "dist": 4, "cost": 5},
            {"u": 1, "v": 2, "dist": 3, "cost": 4},
            {"u": 2, "v": 3, "dist": 4, "cost": 4},
            {"u": 3, "v": 4, "dist": 5, "cost": 7},
            {"u": 2, "v": 5, "dist": 8, "cost": 10},
            {"u": 3, "v": 5, "dist": 7, "cost": 8},
        ],
    }


def set_flash(level: str, message: str):
    st.session_state["flash"] = {"level": level, "message": message}


def show_flash():
    flash = st.session_state.pop("flash", None)
    if not flash:
        return

    level = flash.get("level", "info")
    message = flash.get("message", "")
    if level == "success":
        st.success(message)
    elif level == "warning":
        st.warning(message)
    elif level == "error":
        st.error(message)
    else:
        st.info(message)


@st.cache_resource(show_spinner="Building C++ routing backend...")
def build_engine(engine_path_str: str, source_path_str: str, source_mtime: float):
    engine_path = Path(engine_path_str)
    source_path = Path(source_path_str)
    completed = subprocess.run(
        ["g++", "-std=c++17", "-O2", str(source_path), "-o", str(engine_path)],
        capture_output=True,
        text=True,
        check=False,
    )
    if completed.returncode != 0:
        details = completed.stderr.strip() or completed.stdout.strip() or "Unknown compiler error."
        raise RuntimeError(
            "Could not build the C++ backend. Make sure g++ is available. "
            f"Compiler output: {details}"
        )
    if os.name != "nt":
        engine_path.chmod(engine_path.stat().st_mode | 0o111)
    return str(engine_path)


def prepare_engine(engine_path: Path):
    if not CPP_SOURCE.exists():
        raise RuntimeError(f"C++ source file not found: {CPP_SOURCE}")

    source_mtime = CPP_SOURCE.stat().st_mtime
    needs_build = not engine_path.exists()
    if engine_path.exists() and engine_path.stat().st_mtime < source_mtime:
        needs_build = True

    if needs_build:
        build_engine(str(engine_path), str(CPP_SOURCE), source_mtime)

    return engine_path


def run_engine(engine_path: Path, network_path: Path, args):
    engine_path = prepare_engine(engine_path)
    cmd = [str(engine_path), *args, "--network", str(network_path)]
    completed = subprocess.run(cmd, capture_output=True, text=True, check=False)
    stdout = completed.stdout.strip()
    parsed = None

    if stdout:
        try:
            parsed = json.loads(stdout)
        except json.JSONDecodeError as exc:
            if completed.returncode == 0:
                raise RuntimeError(f"Engine returned invalid JSON: {exc}") from exc

    if completed.returncode != 0:
        if parsed and parsed.get("error"):
            return parsed
        message = completed.stderr.strip() or "C++ engine failed."
        raise RuntimeError(message)

    if parsed is None:
        raise RuntimeError("Engine returned no JSON.")

    return parsed


def read_city_file(path: Path):
    with path.open("r", encoding="utf-8") as handle:
        lines = [line.strip() for line in handle if line.strip()]

    if not lines:
        raise ValueError("city.txt is empty.")

    idx = 0

    def next_line(label: str):
        nonlocal idx
        if idx >= len(lines):
            raise ValueError(f"Invalid city.txt: missing {label}.")
        value = lines[idx]
        idx += 1
        return value

    try:
        n = int(next_line("junction count"))
    except ValueError as exc:
        raise ValueError("Invalid city.txt: bad junction count.") from exc

    if n < 0:
        raise ValueError("Invalid city.txt: junction count cannot be negative.")

    junctions = []
    for row in range(n):
        parts = next_line(f"junction row {row}").split()
        if len(parts) != 3:
            raise ValueError("Invalid junction row in city.txt.")
        junctions.append(
            {
                "id": int(parts[0]),
                "lat": float(parts[1]),
                "lon": float(parts[2]),
            }
        )

    try:
        m = int(next_line("edge count"))
    except ValueError as exc:
        raise ValueError("Invalid city.txt: bad edge count.") from exc

    if m < 0:
        raise ValueError("Invalid city.txt: edge count cannot be negative.")

    edges = []
    for row in range(m):
        parts = next_line(f"edge row {row}").split()
        if len(parts) != 4:
            raise ValueError("Invalid edge row in city.txt.")
        edges.append(
            {
                "u": int(parts[0]),
                "v": int(parts[1]),
                "dist": int(parts[2]),
                "cost": int(parts[3]),
            }
        )

    return {"junctions": junctions, "edges": edges}


def write_city_file(path: Path, data):
    junctions = sorted(data["junctions"], key=lambda item: item["id"])
    edges = list(data["edges"])
    expected_ids = list(range(len(junctions)))
    actual_ids = [junction["id"] for junction in junctions]
    if actual_ids != expected_ids:
        raise ValueError("Junction IDs must be contiguous from 0 to N-1.")

    ids = set(actual_ids)
    for edge in edges:
        u = edge["u"]
        v = edge["v"]
        if u not in ids or v not in ids:
            raise ValueError("Every road endpoint must reference an existing junction.")
        if u == v:
            raise ValueError("Road endpoints must be different junctions.")
        if edge["dist"] <= 0 or edge["cost"] <= 0:
            raise ValueError("Distance and cost must be positive integers.")

    with path.open("w", encoding="utf-8", newline="\n") as handle:
        handle.write(f"{len(junctions)}\n")
        for junction in junctions:
            handle.write(
                f'{junction["id"]} {junction["lat"]:.6f} {junction["lon"]:.6f}\n'
            )
        handle.write(f"{len(edges)}\n")
        for edge in edges:
            handle.write(f'{edge["u"]} {edge["v"]} {edge["dist"]} {edge["cost"]}\n')


def reset_city_file(path: Path):
    write_city_file(path, default_network_data())


def add_junction(path: Path, lat: float, lon: float):
    data = read_city_file(path)
    next_id = len(data["junctions"])
    data["junctions"].append({"id": next_id, "lat": lat, "lon": lon})
    write_city_file(path, data)
    return next_id


def add_road(path: Path, u: int, v: int, dist: int, cost: int):
    data = read_city_file(path)
    ids = {junction["id"] for junction in data["junctions"]}
    if u not in ids or v not in ids:
        raise ValueError("Both road endpoints must be existing junction IDs.")
    if u == v:
        raise ValueError("Road endpoints must be different junctions.")
    if dist <= 0 or cost <= 0:
        raise ValueError("Distance and cost must be positive integers.")

    data["edges"].append({"u": u, "v": v, "dist": dist, "cost": cost})
    write_city_file(path, data)


def same_undirected_edge(edge, u: int, v: int):
    return (edge["u"] == u and edge["v"] == v) or (edge["u"] == v and edge["v"] == u)


def delete_road(path: Path, u: int, v: int, edge_index=None):
    data = read_city_file(path)
    ids = {junction["id"] for junction in data["junctions"]}
    if u not in ids or v not in ids:
        raise ValueError("Both road endpoints must be existing junction IDs.")
    if u == v:
        raise ValueError("Road endpoints must be different junctions.")

    remove_index = None
    if edge_index is not None:
        if edge_index < 0 or edge_index >= len(data["edges"]):
            raise ValueError("Selected road no longer exists.")
        if not same_undirected_edge(data["edges"][edge_index], u, v):
            raise ValueError("Selected road does not match the requested endpoints.")
        remove_index = edge_index
    else:
        for index, edge in enumerate(data["edges"]):
            if same_undirected_edge(edge, u, v):
                remove_index = index
                break

    if remove_index is None:
        raise ValueError(f"No road exists between J{u} and J{v}.")

    removed = data["edges"].pop(remove_index)
    write_city_file(path, data)
    return removed


def delete_junction(path: Path, junction_id: int):
    data = read_city_file(path)
    ids = {junction["id"] for junction in data["junctions"]}
    if junction_id not in ids:
        raise ValueError(f"Junction J{junction_id} does not exist.")

    remaining = [
        junction for junction in sorted(data["junctions"], key=lambda item: item["id"])
        if junction["id"] != junction_id
    ]
    id_map = {junction["id"]: new_id for new_id, junction in enumerate(remaining)}

    reindexed_junctions = [
        {
            "id": id_map[junction["id"]],
            "lat": junction["lat"],
            "lon": junction["lon"],
        }
        for junction in remaining
    ]

    reindexed_edges = []
    removed_roads = 0
    for edge in data["edges"]:
        if edge["u"] == junction_id or edge["v"] == junction_id:
            removed_roads += 1
            continue
        if edge["u"] not in id_map or edge["v"] not in id_map:
            raise ValueError("city.txt has a road with an invalid endpoint.")
        reindexed_edges.append(
            {
                "u": id_map[edge["u"]],
                "v": id_map[edge["v"]],
                "dist": edge["dist"],
                "cost": edge["cost"],
            }
        )

    write_city_file(path, {"junctions": reindexed_junctions, "edges": reindexed_edges})
    return {"removed_roads": removed_roads, "remaining_junctions": len(reindexed_junctions)}


def graph_center(graph):
    junctions = graph.get("junctions", [])
    if not junctions:
        return [28.57, 77.34]
    lat = sum(junction["lat"] for junction in junctions) / len(junctions)
    lon = sum(junction["lon"] for junction in junctions) / len(junctions)
    return [lat, lon]


def edge_locations(edge, by_id):
    u = by_id.get(edge["u"])
    v = by_id.get(edge["v"])
    if u is None or v is None:
        return None
    return [(u["lat"], u["lon"]), (v["lat"], v["lon"])]


def draw_map(graph, selected_mode, route_result=None, mst_result=None, critical_result=None):
    by_id = {junction["id"]: junction for junction in graph.get("junctions", [])}
    fmap = folium.Map(location=graph_center(graph), zoom_start=12, tiles="OpenStreetMap")

    for edge in graph.get("edges", []):
        locations = edge_locations(edge, by_id)
        if not locations:
            continue
        weight = edge.get("weight", edge.get("dist", 0) + edge.get("cost", 0))
        folium.PolyLine(
            locations=locations,
            color=BASE_EDGE_COLOR,
            weight=3,
            opacity=0.42,
            tooltip=f'J{edge["u"]} - J{edge["v"]} | w={weight}',
        ).add_to(fmap)

    if selected_mode == ROUTE_MODE and route_result:
        coords = route_result.get("coords", [])
        if route_result.get("reachable") and coords:
            folium.PolyLine(
                locations=[tuple(coord) for coord in coords],
                color=ROUTE_COLOR,
                weight=8,
                opacity=0.95,
                tooltip=f'Cost: {route_result.get("cost")}',
            ).add_to(fmap)

    if selected_mode == MST_MODE and mst_result:
        for edge in mst_result.get("edges", []):
            locations = edge_locations(edge, by_id)
            if not locations:
                continue
            folium.PolyLine(
                locations=locations,
                color=MST_COLOR,
                weight=7,
                opacity=0.92,
                tooltip=f'MST J{edge["u"]} - J{edge["v"]}',
            ).add_to(fmap)

    if selected_mode == CRITICAL_MODE and critical_result:
        for edge in critical_result.get("bridges", []):
            locations = edge_locations(edge, by_id)
            if not locations:
                continue
            folium.PolyLine(
                locations=locations,
                color=BRIDGE_COLOR,
                weight=8,
                opacity=0.95,
                tooltip=f'Bridge J{edge["u"]} - J{edge["v"]}',
            ).add_to(fmap)

    for junction in graph.get("junctions", []):
        folium.CircleMarker(
            location=(junction["lat"], junction["lon"]),
            radius=6,
            color="#0f172a",
            fill=True,
            fill_color="#38bdf8",
            fill_opacity=0.96,
            tooltip=f'J{junction["id"]}',
        ).add_to(fmap)

    return fmap


def format_road_option(index: int, edge):
    return (
        f'#{index}: J{edge["u"]} - J{edge["v"]} | '
        f'dist {edge["dist"]}, cost {edge["cost"]}'
    )


def ensure_option_state(key: str, options, default_index: int = 0):
    if not options:
        st.session_state.pop(key, None)
        return None
    default_index = max(0, min(default_index, len(options) - 1))
    if st.session_state.get(key) not in options:
        st.session_state[key] = options[default_index]
    return st.session_state[key]


def clicked_changed(old_click, new_click):
    if not old_click:
        return True
    return (
        abs(float(old_click["lat"]) - float(new_click["lat"])) > 0.000001
        or abs(float(old_click["lng"]) - float(new_click["lng"])) > 0.000001
    )


st.title("Smart Road Network")
show_flash()

if "selected_mode" not in st.session_state:
    st.session_state["selected_mode"] = BASE_MAP_MODE

with st.sidebar:
    st.header("Controls")
    with st.expander("Engine", expanded=False):
        engine_path = Path(st.text_input("Binary", value=str(DEFAULT_ENGINE)))
        network_path = Path(st.text_input("Network file", value=str(DEFAULT_NETWORK)))

try:
    graph = run_engine(engine_path, network_path, ["--export-graph"])
except Exception as exc:
    st.error(str(exc))
    st.code(
        "g++ -std=c++17 -O2 FINAL_CP_PROJECT.cpp -o smart_network\n"
        "streamlit run app.py",
        language="bash",
    )
    with st.sidebar:
        st.warning("The network file could not be loaded.")
        if st.button("Reset Map", type="primary", use_container_width=True):
            try:
                reset_city_file(network_path)
                st.session_state["selected_mode"] = BASE_MAP_MODE
                st.session_state.pop("last_clicked", None)
                set_flash("success", "Map reset to the default Noida network.")
                st.rerun()
            except Exception as reset_exc:
                st.error(str(reset_exc))
    st.stop()

junction_ids = sorted(junction["id"] for junction in graph.get("junctions", []))
graph_edges = graph.get("edges", [])
selected_mode = st.session_state.get("selected_mode", BASE_MAP_MODE)

if junction_ids:
    ensure_option_state("add_road_u", junction_ids, 0)
    ensure_option_state("add_road_v", junction_ids, 1 if len(junction_ids) > 1 else 0)
    ensure_option_state("delete_junction_id", junction_ids, 0)
    ensure_option_state("route_src", junction_ids, 0)
    ensure_option_state("route_dst", junction_ids, 1 if len(junction_ids) > 1 else 0)
else:
    for key in ("add_road_u", "add_road_v", "delete_junction_id", "route_src", "route_dst"):
        st.session_state.pop(key, None)

road_indices = list(range(len(graph_edges)))
ensure_option_state("delete_road_index", road_indices, 0)

clicked = st.session_state.get("last_clicked")

with st.sidebar:
    editor_tab, routing_tab, visual_tab = st.tabs(
        ["Network Editor", "Routing & Analysis", "Global Visualizations"]
    )

    with editor_tab:
        st.subheader("Add Junction")
        if clicked:
            lat = float(clicked["lat"])
            lon = float(clicked["lng"])
            st.caption(f"Last map click: {lat:.6f}, {lon:.6f}")
            if st.button("Add Junction at Clicked Location", type="primary", use_container_width=True):
                try:
                    new_id = add_junction(network_path, lat, lon)
                    set_flash("success", f"Added J{new_id}.")
                    st.rerun()
                except Exception as exc:
                    st.error(str(exc))
        else:
            st.info("Click the map to capture coordinates for a new junction.")

        st.divider()
        st.subheader("Add Road")
        with st.form("add-road-form", clear_on_submit=True):
            if len(junction_ids) < 2:
                st.caption("Add at least two junctions before creating a road.")
                road_submit = st.form_submit_button("Add Road", use_container_width=True, disabled=True)
            else:
                road_u = st.selectbox("From", options=junction_ids, key="add_road_u")
                road_v = st.selectbox("To", options=junction_ids, key="add_road_v")
                road_dist = st.number_input("Distance", min_value=1, value=5, step=1)
                road_cost = st.number_input("Cost", min_value=1, value=5, step=1)
                road_submit = st.form_submit_button("Add Road", use_container_width=True)

        if road_submit:
            try:
                add_road(network_path, int(road_u), int(road_v), int(road_dist), int(road_cost))
                set_flash("success", f"Added road J{int(road_u)} - J{int(road_v)}.")
                st.rerun()
            except Exception as exc:
                st.error(str(exc))

        st.divider()
        st.subheader("Delete Junction")
        with st.form("delete-junction-form"):
            if not junction_ids:
                st.caption("No junctions are available to delete.")
                delete_junction_submit = st.form_submit_button(
                    "Delete Junction", use_container_width=True, disabled=True
                )
            else:
                delete_junction_id = st.selectbox(
                    "Junction",
                    options=junction_ids,
                    key="delete_junction_id",
                    help="Remaining junctions and roads are reindexed to keep IDs contiguous.",
                )
                delete_junction_submit = st.form_submit_button(
                    "Delete Junction", use_container_width=True
                )

        if delete_junction_submit:
            try:
                result = delete_junction(network_path, int(delete_junction_id))
                set_flash(
                    "success",
                    (
                        f"Deleted J{int(delete_junction_id)}, removed "
                        f'{result["removed_roads"]} connected roads, and reindexed the graph.'
                    ),
                )
                st.session_state["selected_mode"] = BASE_MAP_MODE
                st.rerun()
            except Exception as exc:
                st.error(str(exc))

        st.divider()
        st.subheader("Delete Road")
        with st.form("delete-road-form"):
            if not graph_edges:
                st.caption("No roads are available to delete.")
                delete_road_submit = st.form_submit_button(
                    "Delete Road", use_container_width=True, disabled=True
                )
            else:
                selected_road_index = st.selectbox(
                    "Road",
                    options=road_indices,
                    format_func=lambda index: format_road_option(index, graph_edges[index]),
                    key="delete_road_index",
                )
                selected_road = graph_edges[selected_road_index]
                delete_road_submit = st.form_submit_button("Delete Road", use_container_width=True)

        if delete_road_submit:
            try:
                removed = delete_road(
                    network_path,
                    int(selected_road["u"]),
                    int(selected_road["v"]),
                    edge_index=int(selected_road_index),
                )
                set_flash("success", f'Deleted road J{removed["u"]} - J{removed["v"]}.')
                st.session_state["selected_mode"] = BASE_MAP_MODE
                st.rerun()
            except Exception as exc:
                st.error(str(exc))

        st.divider()
        if st.button("Reset Map", use_container_width=True):
            try:
                reset_city_file(network_path)
                st.session_state["selected_mode"] = BASE_MAP_MODE
                st.session_state.pop("last_clicked", None)
                set_flash("success", "Map reset to the default Noida network.")
                st.rerun()
            except Exception as exc:
                st.error(str(exc))

    with routing_tab:
        st.subheader("Shortest Path")
        if not junction_ids:
            st.warning("Add or reset junctions before routing.")
        else:
            route_src = st.selectbox("Source", options=junction_ids, key="route_src")
            route_dst = st.selectbox("Destination", options=junction_ids, key="route_dst")
            route_mode = st.selectbox("Routing Mode", ["normal", "emergency"], key="route_mode")
            if st.button("Find Shortest Path", type="primary", use_container_width=True):
                selected_mode = ROUTE_MODE
                st.session_state["selected_mode"] = ROUTE_MODE

    with visual_tab:
        st.subheader("Network Views")
        if st.button("Show Base Map", use_container_width=True):
            selected_mode = BASE_MAP_MODE
            st.session_state["selected_mode"] = BASE_MAP_MODE
        if st.button("Kruskal Minimum Spanning Tree", use_container_width=True):
            selected_mode = MST_MODE
            st.session_state["selected_mode"] = MST_MODE
        if st.button("Tarjan Critical Roads", use_container_width=True):
            selected_mode = CRITICAL_MODE
            st.session_state["selected_mode"] = CRITICAL_MODE
        st.caption("MST returns a spanning forest when the network is disconnected.")

route_result = None
mst_result = None
critical_result = None

try:
    if selected_mode == ROUTE_MODE:
        if junction_ids:
            route_result = run_engine(
                engine_path,
                network_path,
                [
                    "--route",
                    "--src",
                    str(int(st.session_state["route_src"])),
                    "--dst",
                    str(int(st.session_state["route_dst"])),
                    "--mode",
                    st.session_state.get("route_mode", "normal"),
                ],
            )
        else:
            route_result = {"error": "Add or reset junctions before routing.", "reachable": False}
    elif selected_mode == MST_MODE:
        mst_result = run_engine(engine_path, network_path, ["--mst"])
    elif selected_mode == CRITICAL_MODE:
        critical_result = run_engine(engine_path, network_path, ["--critical"])
except Exception as exc:
    st.warning(str(exc))

st.caption(f"Current view: {selected_mode}")

if not junction_ids:
    st.warning("The network has no junctions. Use Reset Map or add a junction from a map click.")

if route_result:
    if route_result.get("error"):
        st.warning(route_result["error"])
    elif route_result.get("reachable"):
        st.metric("Route cost", route_result.get("cost"))
        st.caption("Path: " + " -> ".join(f'J{node}' for node in route_result.get("path", [])))
    else:
        st.warning("No path exists between the selected junctions.")

if mst_result:
    st.metric("MST cost", mst_result.get("total_cost", 0))
    if not mst_result.get("connected", True):
        st.warning("The network is disconnected, so the highlighted result is a spanning forest.")

if critical_result:
    st.metric("Critical roads", len(critical_result.get("bridges", [])))

map_state = st_folium(
    draw_map(graph, selected_mode, route_result, mst_result, critical_result),
    use_container_width=True,
    height=680,
    key="smart-road-map",
)

if map_state and map_state.get("last_clicked"):
    new_click = map_state["last_clicked"]
    if clicked_changed(st.session_state.get("last_clicked"), new_click):
        st.session_state["last_clicked"] = new_click
        st.rerun()
