#!/usr/bin/env python3
"""
steering_file.py - configure and run the Geant4 simulation of the BSO prototype.

Workflow:
  1. read the geometry from GEOMETRY_FILE (XML): station parameters and the
     calorimeter crystal by crystal; apply GEOMETRY_PARAMETERS;
  2. write the Geant4 input macros into MACRO_DIR: geometry.mac (/testbeam/...
     commands of DetectorConstructionMessenger), beam_<run>.mac (/gps/...) and run.mac;
  3. run the executable built from prototype-2026.cc with those macros.
     The .root files are written to ROOT_OUTPUT_DIR (can be on EOS).

Usage:
  python3 steering_file.py                  # write the macros and run
  python3 steering_file.py --dry-run        # only write the macros
  python3 steering_file.py --vis            # open the GUI with the configured geometry and beam
  python3 steering_file.py --list-geometry  # print parameters and crystals, then exit

All settings are in the CONFIGURATION section below.
Quantities with units are tuples (value, "unit") using Geant4 unit names
(mm, cm, m, um, rad, mrad, deg, MeV, GeV, ...).
"""

import argparse
import copy
import json
import math
import os
import secrets
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

REPO_DIR = Path(__file__).resolve().parent


# =============================================================================
#  Beam presets. Each function returns a dictionary that overrides BEAM
#  (use it as the "beam" entry of a run in RUNS).
# =============================================================================

# Mixed PS T10 beam (fractions from the old macros/beam_PST10_*GeV.mac)
PST10 = {
    #  E [GeV]: (sigma_x [cm], sigma_y [cm], {particle: fraction})
    1: (2.8, 1.6, {"e+": 0.80, "pi+": 0.06, "proton": 0.02, "mu+": 0.01, "kaon+": 0.01}),
    2: (1.4, 0.9, {"e+": 0.40, "pi+": 0.40, "proton": 0.26, "mu+": 0.02, "kaon+": 0.01}),
    3: (1.0, 0.6, {"e+": 0.18, "pi+": 0.57, "proton": 0.22, "mu+": 0.02, "kaon+": 0.01}),
    4: (0.8, 0.5, {"e+": 0.08, "pi+": 0.63, "proton": 0.26, "mu+": 0.02, "kaon+": 0.01}),
    5: (0.6, 0.4, {"e+": 0.04, "pi+": 0.61, "proton": 0.29, "mu+": 0.02, "kaon+": 0.02}),
}


def pst10_beam(energy_gev, only=None):
    """Realistic mixed T10 beam at energy_gev (1..5 GeV), 0.7% energy spread.
    only: list of particles to keep (e.g. ["e+"]), None = all of them."""
    sx, sy, fractions = PST10[energy_gev]
    sources = [
        {"particle": p, "weight": w,
         "energy": (energy_gev, "GeV"), "energy_sigma": (0.007 * energy_gev, "GeV")}
        for p, w in fractions.items() if only is None or p in only
    ]
    return {"sigma_xy": (sx, sy, "cm"), "divergence_xy": (0.0, 0.0, "mrad"), "sources": sources}


def ideal_beam(particle, energy_gev, energy_sigma_gev=0.0,
               sigma_xy=(0.0, 0.0, "cm"), divergence_xy=(0.0, 0.0, "mrad")):
    """Ideal single-particle beam: by default mono-energetic, point-like and parallel
    to the beam direction. Examples: ideal_beam("e-", 5), ideal_beam("mu-", 10),
    ideal_beam("e-", 3, sigma_xy=(0.5, 0.5, "cm")) to add only a position spread."""
    return {
        "sigma_xy": sigma_xy,
        "divergence_xy": divergence_xy,
        "sources": [{"particle": particle, "weight": 1.0,
                     "energy": (energy_gev, "GeV"), "energy_sigma": (energy_sigma_gev, "GeV")}],
    }


# =============================================================================
#  CONFIGURATION
# =============================================================================

# --- executable (CMake puts it in the repository folder) ---------------------
EXECUTABLE = REPO_DIR / "prototype-2026"

# --- geometry -----------------------------------------------------------------
# XML file with the geometry: station parameters (<parameters>) and calorimeter
# crystal by crystal (<calorimeter>). The steering file translates it into the
# /testbeam/... commands of DetectorConstructionMessenger.
GEOMETRY_FILE = REPO_DIR / "geometry" / "geometry.xml"

# Overrides the <parameter> entries of the XML file (same name).
# To list the available names:  python3 steering_file.py --list-geometry
GEOMETRY_PARAMETERS = {
    # "MM2_z": (35.0, "cm"),
    # "Station1_enabled": False,       # removes MicroMegas 1 + plastic 1
    # "Station1_angleY": (2.0, "deg"),
    # "Calo_back_z": (105.0, "cm"),    # z of the back faces of the rear crystals
    # "Calo_x": (0.5, "cm"),           # transverse shift (x<0 = left of the beam)
}

CHECK_OVERLAPS = True

# materials defined in DetectorConstruction (besides the NIST G4_... ones)
KNOWN_MATERIALS = ("BSO", "PWO", "MMGas")

# --- input macros and output files -----------------------------------------------
# Generated Geant4 input macros (geometry.mac, beam_*.mac, run.mac), the log
# and steering_config.json go here.
MACRO_DIR = REPO_DIR / "g4_macros" / "default"

# The .root output files go here (one per run, named after the run).
# Can be an absolute path on EOS, e.g. Path("/eos/user/d/dboccanf/bso2026/test").
# Use the /eos/... path (FUSE mount on lxplus), not a root:// URL.
ROOT_OUTPUT_DIR = REPO_DIR / "root_output"

# --- run ----------------------------------------------------------------------
N_THREADS = 4
SEEDS = (347614, 458825)    # None -> random seeds (saved in steering_config.json)
PRINT_PROGRESS = 1000
VERBOSE = False             # True: echo every macro command and print every overlap check
OPTICAL_PROCESSES = []      # e.g. ["Cerenkov", "Scintillation"] (all switched off by default in main)
EXTRA_COMMANDS = []         # extra Geant4 commands, executed before /run/initialize

# --- default beam (every run can override any key) ------------------------------
BEAM = {
    "position": (0.0, 0.0, -50.0, "cm"),     # centre of the source
    "sigma_xy": (0.0, 0.0, "cm"),            # gaussian position spread (0 = point-like)
    "direction": (0.0, 0.0, 1.0),            # mean direction
    "divergence_xy": (0.0, 0.0, "mrad"),     # gaussian angular divergence (0 = parallel)
    "sources": [                             # one or more species, weighted with "weight"
        {"particle": "e+", "weight": 1.0,
         "energy": (5.0, "GeV"), "energy_sigma": (0.0, "GeV")},
    ],
}

# --- list of runs: same geometry and seeds, one .root file per run ------------
RUNS = [
    {"name": "e+_5GeV", "n_events": 100},
]

# Example: ideal beams (single particle, no energy/position spread, parallel)
# RUNS = [
#     {"name": "e-_5GeV_ideal",   "n_events": 1000, "beam": ideal_beam("e-", 5.0)},
#     {"name": "mu-_10GeV_ideal", "n_events": 1000, "beam": ideal_beam("mu-", 10.0)},
# ]

# Example: energy scan with the realistic mixed T10 beam (like the old macros/run.mac)
# RUNS = [
#     {"name": f"PST10_{E}GeV", "n_events": 10000, "beam": pst10_beam(E)}
#     for E in (1, 2, 3, 4, 5)
# ]

# =============================================================================
#  End of configuration
# =============================================================================


# ----------------------------------------------------------------- geometry --
LENGTH_UNITS = {"um": 1e-3, "mm": 1.0, "cm": 10.0, "m": 1000.0}

# XML <parameter> -> DetectorConstructionMessenger command
PARAMETER_COMMANDS = {
    "Station1_enabled": "/testbeam/setMicroMegas1",
    "MM1_z":            "/testbeam/setMicroMegas1Position",
    "Plastic1_z":       "/testbeam/setPlastic1Position",
    "VDet1_z":          "/testbeam/setVirtualDetector1Position",
    "Station1_angleX":  "/testbeam/setStation1AngleX",
    "Station1_angleY":  "/testbeam/setStation1AngleY",
    "Station2_enabled": "/testbeam/setMicroMegas2",
    "MM2_z":            "/testbeam/setMicroMegas2Position",
    "Plastic2_z":       "/testbeam/setPlastic2Position",
    "VDet2_z":          "/testbeam/setVirtualDetector2Position",
    "Station2_angleX":  "/testbeam/setStation2AngleX",
    "Station2_angleY":  "/testbeam/setStation2AngleY",
    "Box_z":            "/testbeam/setBoxPosition",
    "VDet3_z":          "/testbeam/setVirtualDetector3Position",
}
# parameters used by the steering file itself to place the crystals
CALO_PARAMETERS = ("Calo_back_z", "Calo_x", "Calo_y")


def load_geometry(path):
    root = ET.parse(path).getroot()
    if root.tag != "geometry":
        sys.exit(f"[steering] {path}: the root element must be <geometry>")
    return root


def read_parameters(root):
    """{name: value} where value is a bool or a (number, unit) tuple."""
    params = {}
    sec = root.find("parameters")
    for el in (sec if sec is not None else []):
        if el.tag != "parameter":
            continue
        name, value, unit = el.get("name"), el.get("value"), el.get("unit")
        if name not in PARAMETER_COMMANDS and name not in CALO_PARAMETERS:
            sys.exit(f"[steering] unknown parameter '{name}' in {GEOMETRY_FILE}. "
                     f"Valid: {', '.join(list(PARAMETER_COMMANDS) + list(CALO_PARAMETERS))}")
        if name.endswith("_enabled"):
            params[name] = value.strip().lower() in ("true", "1", "yes")
        else:
            params[name] = (float(value), unit)
    return params


def apply_parameter_overrides(params, overrides):
    for name, value in overrides.items():
        if name not in params:
            sys.exit(f"[steering] GEOMETRY_PARAMETERS: '{name}' is not defined in the XML file. "
                     f"Available: {', '.join(params)}")
        if name.endswith("_enabled"):
            params[name] = bool(value)
        else:
            if not (isinstance(value, (tuple, list)) and len(value) == 2):
                sys.exit(f"[steering] GEOMETRY_PARAMETERS['{name}'] must be (value, \"unit\")")
            params[name] = (float(value[0]), value[1])
    return params


def _to_mm(name, value):
    v, unit = value
    if unit not in LENGTH_UNITS:
        sys.exit(f"[steering] parameter {name}: invalid length unit '{unit}'")
    return v * LENGTH_UNITS[unit]


def _num(el, attr, scale, default=None, required=False):
    v = el.get(attr)
    if v is None:
        if required:
            sys.exit(f"[steering] calorimeter: missing attribute '{attr}' in <{el.tag} {el.attrib}>")
        return default
    try:
        return float(v) * scale
    except ValueError:
        sys.exit(f"[steering] calorimeter: non-numeric value {attr}=\"{v}\" in <{el.tag}>")


def load_calorimeter(root):
    """Read <calorimeter> and return (crystals, z_back).
    Sizes in mm. z_front is measured from the front face of the front matrix (z=0);
    z_back is the plane where the back faces of the rear crystals are aligned.
    "x" follows the XML convention (x<0 = left of the beam)."""
    calo = root.find("calorimeter")
    if calo is None:
        sys.exit(f"[steering] {GEOMETRY_FILE}: missing <calorimeter> section")
    unit = calo.get("lunit", "mm")
    if unit not in LENGTH_UNITS:
        sys.exit(f"[steering] <calorimeter>: invalid lunit '{unit}' ({', '.join(LENGTH_UNITS)})")
    k = LENGTH_UNITS[unit]
    gap = _num(calo, "gap_front_rear", k, 0.0)

    crystals = []
    for tag in ("front", "rear"):
        mat = calo.find(tag)
        if mat is None:
            continue
        pitch = _num(mat, "pitch", k)
        px = _num(mat, "pitch_x", k, pitch)
        py = _num(mat, "pitch_y", k, pitch)
        nrows = int(mat.get("nrows", 3))
        ncols = int(mat.get("ncols", 3))
        seen = set()
        for c in mat.findall("crystal"):
            row, col = int(c.get("row")), int(c.get("col"))
            if not (0 <= row < nrows and 0 <= col < ncols):
                sys.exit(f"[steering] calorimeter {tag}: row={row} col={col} outside the {nrows}x{ncols} matrix")
            if (row, col) in seen:
                sys.exit(f"[steering] calorimeter {tag}: crystal row={row} col={col} defined twice")
            seen.add((row, col))
            sec = _num(c, "section", k)
            sx = _num(c, "section_x", k, sec)
            sy = _num(c, "section_y", k, sec)
            if sx is None or sy is None:
                sys.exit(f"[steering] calorimeter {tag} r{row}c{col}: missing section (or section_x/section_y)")
            x = _num(c, "x", k)
            y = _num(c, "y", k)
            if x is None:
                if px is None:
                    sys.exit(f"[steering] calorimeter {tag}: pitch needed (or x for every crystal)")
                x = (col - (ncols - 1) / 2) * px
            if y is None:
                if py is None:
                    sys.exit(f"[steering] calorimeter {tag}: pitch needed (or y for every crystal)")
                y = ((nrows - 1) / 2 - row) * py
            material = c.get("material")
            if not material:
                sys.exit(f"[steering] calorimeter {tag} r{row}c{col}: missing material")
            if material not in KNOWN_MATERIALS and not material.startswith("G4_"):
                sys.exit(f"[steering] calorimeter {tag} r{row}c{col}: material '{material}' is not defined "
                         f"in DetectorConstruction (use {', '.join(KNOWN_MATERIALS)} or a NIST name G4_...)")
            crystals.append({
                "matrix": tag, "row": row, "col": col, "copy": row * ncols + col,
                "material": material,
                "sx": sx, "sy": sy, "length": _num(c, "length", k, required=True),
                "x": x + _num(c, "dx", k, 0.0), "y": y + _num(c, "dy", k, 0.0),
                "dz": _num(c, "dz", k, 0.0),
            })
    if not crystals:
        sys.exit(f"[steering] {GEOMETRY_FILE}: no crystal defined")

    # along z: front faces of the front crystals aligned at z=0, back faces of the
    # rear crystals aligned at z_back = (longest front) + gap + (longest rear)
    front = [c for c in crystals if c["matrix"] == "front"]
    rear = [c for c in crystals if c["matrix"] == "rear"]
    max_front = max((c["length"] for c in front), default=0.0)
    max_rear = max((c["length"] for c in rear), default=0.0)
    z_back = max_front + (gap + max_rear if rear else 0.0)
    for c in front:
        c["z_front"] = c["dz"]
    for c in rear:
        c["z_front"] = z_back - c["length"] + c["dz"]

    # overlap check between crystals (axis-aligned boxes)
    def span(c):
        return ((c["x"] - c["sx"] / 2, c["x"] + c["sx"] / 2),
                (c["y"] - c["sy"] / 2, c["y"] + c["sy"] / 2),
                (c["z_front"], c["z_front"] + c["length"]))
    eps = 1e-9
    for i, a in enumerate(crystals):
        for b in crystals[i + 1:]:
            if all(lo1 < hi2 - eps and lo2 < hi1 - eps
                   for (lo1, hi1), (lo2, hi2) in zip(span(a), span(b))):
                sys.exit(f"[steering] calorimeter: crystals {a['matrix']} r{a['row']}c{a['col']} and "
                         f"{b['matrix']} r{b['row']}c{b['col']} overlap (check pitch/section/gap)")
    return crystals, z_back


def place_crystals(crystals, z_back, params):
    """Add to every crystal its centre in the Geant4 world frame (mm).
    XML x: negative = left of the beam. In Geant4 (right-handed, y up, z along the
    beam) the left of the beam is positive x, hence x_G4 = -x."""
    back_z = _to_mm("Calo_back_z", params["Calo_back_z"])
    calo_x = _to_mm("Calo_x", params.get("Calo_x", (0.0, "mm")))
    calo_y = _to_mm("Calo_y", params.get("Calo_y", (0.0, "mm")))
    for c in crystals:
        c["g4_x"] = -(c["x"] + calo_x) + 0.0
        c["g4_y"] = c["y"] + calo_y + 0.0
        c["g4_z"] = back_z - z_back + c["z_front"] + c["length"] / 2


def geometry_commands(params, crystals):
    lines = ["# geometry generated by steering_file.py", f"# source: {GEOMETRY_FILE}",
             f"/testbeam/setCheckOverlaps {'true' if CHECK_OVERLAPS else 'false'}",
             f"/testbeam/setVerbose {'true' if VERBOSE else 'false'}"]
    for name, cmd in PARAMETER_COMMANDS.items():
        if name not in params:
            continue
        v = params[name]
        if isinstance(v, bool):
            lines.append(f"{cmd} {'true' if v else 'false'}")
        else:
            lines.append(f"{cmd} {v[0]:g} {v[1]}")
    lines += ["", "# calorimeter: matrix copyNo material sizeX sizeY length x y z unit (centre, Geant4 frame)",
              "/testbeam/calo/clearCrystals"]
    for c in crystals:
        lines.append(f"/testbeam/calo/addCrystal {c['matrix']} {c['copy']} {c['material']} "
                     f"{c['sx']:.6g} {c['sy']:.6g} {c['length']:.6g} "
                     f"{c['g4_x']:.6g} {c['g4_y']:.6g} {c['g4_z']:.6g} mm")
    return "\n".join(lines) + "\n"


def print_geometry(params, crystals, z_back):
    print("Parameters (<parameters>):")
    for name, v in params.items():
        print(f"  {name:18s} = {v if isinstance(v, bool) else f'{v[0]:g} {v[1]}'}")
    print("\nCalorimeter (mm). x: XML convention (x<0 = left of the beam; in Geant4 x_G4 = -x).")
    print(f"z_start/z_end from the front face of the front matrix; rear back faces at {z_back:.2f}; "
          f"z_G4 = centre in the world")
    print(f"  {'matrix':7s} {'r':>2s} {'c':>2s} {'mat':>6s} {'sec_x':>6s} {'sec_y':>6s} {'length':>6s} "
          f"{'x':>7s} {'y':>7s} {'z_start':>7s} {'z_end':>7s} {'z_G4':>8s}")
    for c in crystals:
        print(f"  {c['matrix']:7s} {c['row']:2d} {c['col']:2d} {c['material']:>6s} {c['sx']:6.2f} {c['sy']:6.2f} "
              f"{c['length']:6.1f} {c['x']:7.2f} {c['y']:7.2f} {c['z_front']:7.1f} "
              f"{c['z_front'] + c['length']:7.1f} {c['g4_z']:8.2f}")


# ------------------------------------------------------------------- macros --
def _vec(v):
    return " ".join(f"{x + 0.0:g}" for x in v)


def _norm(v):
    n = math.sqrt(sum(x * x for x in v))
    if n == 0:
        sys.exit("[steering] the beam direction cannot be a null vector")
    return [x / n for x in v]


def _cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def _transverse_axes(d):
    """Transverse axes e1, e2 (right-handed, e1 x e2 = d). For d = z they are x and y."""
    ref = [1.0, 0.0, 0.0] if abs(d[0]) < 0.9 else [0.0, 1.0, 0.0]
    dot = sum(r * x for r, x in zip(ref, d))
    e1 = _norm([r - dot * x for r, x in zip(ref, d)])
    e2 = _cross(d, e1)
    return e1, e2


def beam_macro(beam):
    x, y, z, pos_unit = beam["position"]
    sx, sy, sig_unit = beam["sigma_xy"]
    ax, ay, ang_unit = beam["divergence_xy"]
    d = _norm(beam["direction"])
    e1, e2 = _transverse_axes(d)

    lines = ["# beam generated by steering_file.py",
             "/gps/source/clear",
             "/gps/source/multiplevertex false"]
    if not beam["sources"]:
        sys.exit("[steering] the beam needs at least one source")
    for i, src in enumerate(beam["sources"]):
        e, e_unit = src["energy"]
        es, es_unit = src.get("energy_sigma", (0.0, "GeV"))
        lines += ["", f"# source {i}: {src['particle']}",
                  f"/gps/source/add {src.get('weight', 1.0):g}",
                  f"/gps/particle {src['particle']}"]
        # position
        if sx > 0 or sy > 0:
            lines += ["/gps/pos/type Beam",
                      f"/gps/pos/rot1 {_vec(e1)}",
                      f"/gps/pos/rot2 {_vec(e2)}",
                      f"/gps/pos/sigma_x {sx:g} {sig_unit}",
                      f"/gps/pos/sigma_y {sy:g} {sig_unit}"]
        else:
            lines.append("/gps/pos/type Point")
        lines.append(f"/gps/pos/centre {x:g} {y:g} {z:g} {pos_unit}")
        # direction
        if ax > 0 or ay > 0:
            # beam2d generates around -axis3, with axis3 = rot1 x rot2:
            # rot1 = -e1, rot2 = e2  ->  axis3 = -d  ->  beam along +d
            lines += ["/gps/ang/type beam2d",
                      f"/gps/ang/rot1 {_vec([-c for c in e1])}",
                      f"/gps/ang/rot2 {_vec(e2)}",
                      f"/gps/ang/sigma_x {ax:g} {ang_unit}",
                      f"/gps/ang/sigma_y {ay:g} {ang_unit}"]
        else:
            lines.append(f"/gps/direction {_vec(d)}")
        # energy
        if es > 0:
            lines += ["/gps/ene/type Gauss",
                      f"/gps/ene/mono {e:g} {e_unit}",
                      f"/gps/ene/sigma {es:g} {es_unit}"]
        else:
            lines += ["/gps/ene/type Mono", f"/gps/ene/mono {e:g} {e_unit}"]
    return "\n".join(lines) + "\n"


def header_commands(geometry_path):
    level = 1 if VERBOSE else 0
    lines = [f"/control/verbose {level}",     # echo of the executed commands
             f"/run/verbose {level}",
             "/event/verbose 0",
             "/tracking/verbose 0",
             f"/process/em/verbose {level}",  # EM physics tables at initialisation
             f"/process/had/verbose {level}", # hadronic physics summary at initialisation
             f"/control/execute {geometry_path}"]
    for proc in OPTICAL_PROCESSES:
        lines.append(f"/process/optical/processActivation {proc} true")
    lines += list(EXTRA_COMMANDS)
    return lines


def write_macros(macro_dir, root_dir, geometry_path, runs, seeds, vis=False):
    beam_files = []
    for run in runs:
        beam = copy.deepcopy(BEAM)
        beam.update(run.get("beam", {}))
        f = macro_dir / f"beam_{run['name']}.mac"
        f.write_text(beam_macro(beam))
        beam_files.append(f)

    if vis:
        # in interactive mode main.cc executes init_vis.mac and gui.mac from the current folder
        lines = header_commands(geometry_path) + [
            "/run/initialize",
            f"/control/execute {REPO_DIR / 'vis.mac'}",
            f"/control/execute {beam_files[0]}",
            f"/run/setfilenamesave {root_dir / ('vis_' + runs[0]['name'])}",
        ]
        (macro_dir / "init_vis.mac").write_text("\n".join(lines) + "\n")
        shutil.copy(REPO_DIR / "gui.mac", macro_dir / "gui.mac")
        return macro_dir / "init_vis.mac"

    lines = ["# macro generated by steering_file.py"] + header_commands(geometry_path)
    if N_THREADS and N_THREADS > 0:
        lines.append(f"/run/numberOfThreads {N_THREADS}")
    lines += ["/run/initialize",
              f"/random/setSeeds {seeds[0]} {seeds[1]}",
              f"/run/printProgress {PRINT_PROGRESS}"]
    for run, bf in zip(runs, beam_files):
        lines += ["", f"# ---- run {run['name']}",
                  f"/control/execute {bf}",
                  f"/run/setfilenamesave {root_dir / run['name']}",   # RunAction appends .root
                  f"/run/beamOn {int(run['n_events'])}"]
    run_mac = macro_dir / "run.mac"
    run_mac.write_text("\n".join(lines) + "\n")
    return run_mac


# --------------------------------------------------------------------- main --
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="only write the macros, do not run")
    ap.add_argument("--vis", action="store_true", help="open the graphical session instead of batch mode")
    ap.add_argument("--list-geometry", action="store_true", help="print parameters and crystals, then exit")
    args = ap.parse_args()

    root = load_geometry(GEOMETRY_FILE)
    params = apply_parameter_overrides(read_parameters(root), GEOMETRY_PARAMETERS)
    if "Calo_back_z" not in params:
        sys.exit(f"[steering] {GEOMETRY_FILE}: missing parameter Calo_back_z")
    crystals, z_back = load_calorimeter(root)
    place_crystals(crystals, z_back, params)
    if args.list_geometry:
        print_geometry(params, crystals, z_back)
        return 0

    names = [r["name"] for r in RUNS]
    if not RUNS or len(set(names)) != len(names):
        sys.exit("[steering] RUNS must contain at least one run, with all names different")

    macro_dir = Path(MACRO_DIR).resolve()
    macro_dir.mkdir(parents=True, exist_ok=True)
    root_dir = Path(ROOT_OUTPUT_DIR).expanduser().resolve()
    try:
        root_dir.mkdir(parents=True, exist_ok=True)
    except OSError as err:
        sys.exit(f"[steering] cannot create ROOT_OUTPUT_DIR {root_dir}: {err}")
    if not os.access(root_dir, os.W_OK):
        sys.exit(f"[steering] ROOT_OUTPUT_DIR {root_dir} is not writable "
                 f"(on lxplus check the EOS path and your Kerberos token: klist / kinit)")

    geometry_path = macro_dir / "geometry.mac"
    geometry_path.write_text(geometry_commands(params, crystals))

    seeds = SEEDS or (secrets.randbelow(2**31 - 1) + 1, secrets.randbelow(2**31 - 1) + 1)
    macro = write_macros(macro_dir, root_dir, geometry_path, RUNS, seeds, vis=args.vis)

    # snapshot of the configuration, for reproducibility
    snapshot = {
        "geometry_source": str(GEOMETRY_FILE), "geometry_parameters": params,
        "calorimeter_crystals": crystals, "beam_default": BEAM, "runs": RUNS,
        "seeds": list(seeds), "n_threads": N_THREADS, "optical_processes": OPTICAL_PROCESSES,
        "extra_commands": EXTRA_COMMANDS, "root_output_dir": str(root_dir),
    }
    (macro_dir / "steering_config.json").write_text(json.dumps(snapshot, indent=2, default=str))

    print(f"[steering] input macros : {macro_dir}")
    print(f"[steering] root output  : {root_dir}")
    if args.dry_run:
        return 0

    exe = Path(EXECUTABLE)
    if not exe.is_file():
        sys.exit(f"[steering] executable {exe} not found: build the project first (cmake + make)")

    cmd = [str(exe)] if args.vis else [str(exe), "-m", str(macro)]
    print(f"[steering] running      : {' '.join(cmd)}  (in {macro_dir})")
    log_path = macro_dir / ("vis.log" if args.vis else "run.log")
    with open(log_path, "w") as log:
        proc = subprocess.Popen(cmd, cwd=macro_dir, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, bufsize=1)
        for line in proc.stdout:
            sys.stdout.write(line)
            log.write(line)
        rc = proc.wait()
    print(f"[steering] done (exit code {rc}), log in {log_path}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
