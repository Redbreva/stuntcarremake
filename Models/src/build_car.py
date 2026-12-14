"""Build a rugged 80s/90s tubular V8 stunt car (car.blend + car.glb) and render previews."""

import math
import os
import bpy
import bmesh
from mathutils import Vector, Matrix


# Models/src holds this script and the .blend; the game's .glb goes in Models, the renders in Models/previews
OUT_DIR = os.path.dirname(os.path.abspath(__file__))
MODELS_DIR = os.path.dirname(OUT_DIR)
PREVIEW_DIR = os.path.join(MODELS_DIR, "previews")
BLEND_PATH = os.path.join(OUT_DIR, "car.blend")
GLB_PATH = os.path.join(MODELS_DIR, "car.glb")

# Game coordinate (cm) -> Blender (m): X_bl = X_g/100, Y_bl = -Z_g/100, Z_bl = Y_g/100
def g2b(xg, yg, zg):
    return Vector((xg / 100.0, -zg / 100.0, yg / 100.0))


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgba(hex_rgb):
    r = srgb_to_linear(((hex_rgb >> 16) & 0xFF) / 255.0)
    g = srgb_to_linear(((hex_rgb >> 8) & 0xFF) / 255.0)
    b = srgb_to_linear((hex_rgb & 0xFF) / 255.0)
    return (r, g, b, 1.0)


def make_material(name, hex_rgb, metallic=0.0, roughness=0.5, fixed_colour=False):
    mat = bpy.data.materials.new(name=name)
    if mat.node_tree is None:
        mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()

    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (280, 0)
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (0, 0)
    bsdf.inputs["Base Color"].default_value = hex_rgba(hex_rgb)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    if fixed_colour:
        mat["scr_fixed_colour"] = 1
    return mat


def ensure_material_slot(obj, mat):
    for idx, m in enumerate(obj.data.materials):
        if m == mat:
            return idx
    obj.data.materials.append(mat)
    return len(obj.data.materials) - 1


def create_mesh_object(name, bm, mat, location=(0.0, 0.0, 0.0), smooth=True):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = smooth
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = location
    bpy.context.collection.objects.link(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def join_into_target(target_obj, part_objs):
    """Join part_objs into target_obj without modifying target_obj's origin/location."""
    bpy.ops.object.select_all(action="DESELECT")
    target_obj.select_set(True)
    for p in part_objs:
        p.select_set(True)
    bpy.context.view_layer.objects.active = target_obj
    bpy.ops.object.join()


def add_lathe_x_to_bm(bm, uv_layer, profile_rx, segments, mat_index=0, uv_mode="standard"):
    """Revolve profile [(r, x_offset), ...] around local X axis into bm with clean UVs."""
    m = len(profile_rx)
    if m < 2:
        return

    # Compute normalized v coordinates along profile
    if uv_mode == "tyre":
        dists = [0.0]
        for j in range(1, m):
            dr = profile_rx[j][0] - profile_rx[j - 1][0]
            dx = profile_rx[j][1] - profile_rx[j - 1][1]
            dists.append(dists[-1] + math.hypot(dr, dx))
        total = max(dists[-1], 1e-6)
        # Blender's glTF export flips V (v_gltf = 1 - v_blender): set it reversed here so that in the
        # .glb V = 0 is the inner sidewall (-X) and V = 1 the outer (+X), as the game requires
        v_vals = [1.0 - d / total for d in dists]
    else:
        v_vals = [j / (m - 1) for j in range(m)]

    rings = []
    for r, x in profile_rx:
        if r <= 1e-5:
            rings.append([bm.verts.new((x, 0.0, 0.0))])
        else:
            ring = []
            for i in range(segments):
                a = 2.0 * math.pi * i / segments
                ring.append(bm.verts.new((x, r * math.cos(a), r * math.sin(a))))
            rings.append(ring)

    for j in range(m - 1):
        r0, r1 = rings[j], rings[j + 1]
        v0, v1 = v_vals[j], v_vals[j + 1]
        if len(r0) == 1 and len(r1) == 1:
            continue
        elif len(r0) == 1:
            pole = r0[0]
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((pole, r1[i], r1[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = ((u0 + u1) * 0.5, v0)
                f.loops[1][uv_layer].uv = (u0, v1)
                f.loops[2][uv_layer].uv = (u1, v1)
        elif len(r1) == 1:
            pole = r1[0]
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((r0[i], pole, r0[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = (u0, v0)
                f.loops[1][uv_layer].uv = ((u0 + u1) * 0.5, v1)
                f.loops[2][uv_layer].uv = (u1, v0)
        else:
            for i in range(segments):
                i_next = (i + 1) % segments
                u0, u1 = i / segments, (i + 1) / segments
                f = bm.faces.new((r0[i], r1[i], r1[i_next], r0[i_next]))
                f.material_index = mat_index
                f.loops[0][uv_layer].uv = (u0, v0)
                f.loops[1][uv_layer].uv = (u0, v1)
                f.loops[2][uv_layer].uv = (u1, v1)
                f.loops[3][uv_layer].uv = (u1, v0)


def create_lathe_axis(name, profile_ra, origin, axis, segments, mat, uv_mode="standard"):
    """Revolve [(r, along_axis), ...] around arbitrary axis through origin."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    add_lathe_x_to_bm(bm, uv_layer, profile_ra, segments, mat_index=0, uv_mode=uv_mode)

    ax = Vector(axis).normalized()
    quat = Vector((1.0, 0.0, 0.0)).rotation_difference(ax)
    rot_m = quat.to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation(origin) @ rot_m, verts=bm.verts[:])
    return create_mesh_object(name, bm, mat, smooth=True)


def catmull_rom(points, steps_per_seg):
    n = len(points)
    if n < 3 or steps_per_seg <= 1:
        return [Vector(p) for p in points]
    pts = [Vector(p) for p in points]
    out = []
    for i in range(n - 1):
        p1 = pts[i]
        p2 = pts[i + 1]
        p0 = (2.0 * p1 - p2) if i == 0 else pts[i - 1]
        p3 = (2.0 * p2 - p1) if (i + 2 >= n) else pts[i + 2]
        for s in range(steps_per_seg):
            t = s / steps_per_seg
            t2 = t * t
            t3 = t2 * t
            val = 0.5 * (
                (2.0 * p1)
                + (-p0 + p2) * t
                + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
                + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3
            )
            out.append(val)
    out.append(pts[-1])
    return out


def any_perp(d):
    ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    return d.cross(ref).normalized()


def create_swept_tube(
    name,
    points,
    r_start,
    r_end=None,
    sides=14,
    mat=None,
    smooth_steps=0,
    cap_start=False,
    cap_end=False,
    uv_mode="standard",
    bevel_end=False,
):
    """Parallel-transport swept tube with clean UVs (no twist)."""
    if r_end is None:
        r_end = r_start
    path = catmull_rom(points, smooth_steps) if smooth_steps > 1 else [Vector(p) for p in points]
    n = len(path)
    if n < 2:
        return None

    tangents = []
    along = [0.0]
    for i in range(n):
        if i == 0:
            d = path[1] - path[0]
        elif i == n - 1:
            d = path[-1] - path[-2]
        else:
            d = path[i + 1] - path[i - 1]
        tangents.append(d.normalized() if d.length > 1e-8 else Vector((0, 0, 1)))
        if i > 0:
            along.append(along[-1] + (path[i] - path[i - 1]).length)

    total = max(along[-1], 1e-6)
    sides_vec = [any_perp(tangents[0])]
    for i in range(1, n):
        proj = sides_vec[-1] - tangents[i] * sides_vec[-1].dot(tangents[i])
        sides_vec.append(proj.normalized() if proj.length > 1e-6 else any_perp(tangents[i]))
    ups = [tangents[i].cross(sides_vec[i]).normalized() for i in range(n)]

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    rings = []
    for i in range(n):
        t = along[i] / total
        r = r_start + (r_end - r_start) * t
        if bevel_end and i == n - 1:
            r *= 1.08
        ring = []
        for s in range(sides):
            a = 2.0 * math.pi * s / sides
            pos = path[i] + (sides_vec[i] * math.cos(a) + ups[i] * math.sin(a)) * r
            ring.append(bm.verts.new(pos))
        rings.append(ring)

    for i in range(n - 1):
        if uv_mode == "exhaust":
            # Blender glTF exporter flips V (v_gltf = 1 - v_blender).
            # Setting v_blender = 1 - along_m * 10 gives v_gltf = along_m * 10 (0 at engine, +len*10 at outlet).
            v0 = 1.0 - along[i] * 10.0
            v1 = 1.0 - along[i + 1] * 10.0
        else:
            v0 = along[i] / 0.14
            v1 = along[i + 1] / 0.14

        for s in range(sides):
            s_next = (s + 1) % sides
            u0, u1 = s / sides, (s + 1) / sides
            f = bm.faces.new((rings[i][s], rings[i + 1][s], rings[i + 1][s_next], rings[i][s_next]))
            f.loops[0][uv_layer].uv = (u0, v0)
            f.loops[1][uv_layer].uv = (u0, v1)
            f.loops[2][uv_layer].uv = (u1, v1)
            f.loops[3][uv_layer].uv = (u1, v0)

    if cap_start:
        f = bm.faces.new(list(reversed(rings[0])))
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)
    if cap_end:
        f = bm.faces.new(rings[-1])
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)

    return create_mesh_object(name, bm, mat, smooth=True)


def create_rounded_box(name, center, half_size, radius, mat, segments=3, rot_euler=(0.0, 0.0, 0.0), uv_scale=0.14):
    """Create a bevelled box with smooth shading and triplanar UVs."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    sx, sy, sz = half_size
    r = min(radius, sx * 0.9, sy * 0.9, sz * 0.9)
    for v in bm.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    if r > 1e-4:
        bmesh.ops.bevel(
            bm,
            geom=bm.edges[:],
            offset=r,
            offset_type="OFFSET",
            segments=segments,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )
    if any(abs(a) > 1e-6 for a in rot_euler):
        from mathutils import Euler
        bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Euler(rot_euler, "XYZ").to_matrix(), verts=bm.verts[:])
    bmesh.ops.translate(bm, vec=center, verts=bm.verts[:])

    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for lp in f.loops:
            co = lp.vert.co
            if az >= ax and az >= ay:
                lp[uv_layer].uv = (co.x / uv_scale, co.y / uv_scale)
            elif ax >= ay:
                lp[uv_layer].uv = (co.y / uv_scale, co.z / uv_scale)
            else:
                lp[uv_layer].uv = (co.x / uv_scale, co.z / uv_scale)

    return create_mesh_object(name, bm, mat, smooth=True)


def create_ellipsoid(name, center, radii, mat, u_seg=24, v_seg=14, rot_euler=(0.0, 0.0, 0.0)):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=u_seg, v_segments=v_seg, radius=1.0)
    rx, ry, rz = radii
    for v in bm.verts:
        v.co.x *= rx
        v.co.y *= ry
        v.co.z *= rz
    if any(abs(a) > 1e-6 for a in rot_euler):
        from mathutils import Euler
        bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Euler(rot_euler, "XYZ").to_matrix(), verts=bm.verts[:])
    bmesh.ops.translate(bm, vec=center, verts=bm.verts[:])
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for lp in f.loops:
            lp[uv_layer].uv = (lp.vert.co.x / 0.2, lp.vert.co.y / 0.2)
    return create_mesh_object(name, bm, mat, smooth=True)


def build_wheel(name, radius, width, location, mats):
    """Build a rugged 80s/90s slot-mag wheel with chunky tyre, dish, spokes, lug nuts & brake disc."""
    hw = width * 0.5
    rim = radius * 0.62

    root_bm = bmesh.new()
    uv_layer = root_bm.loops.layers.uv.verify()

    # Empty mesh container first so we can attach multiple materials cleanly
    wheel_obj = create_mesh_object(name, root_bm, mats["tyre"], location=location, smooth=True)
    wheel_obj["scr_radius"] = float(radius)

    m_tyre = ensure_material_slot(wheel_obj, mats["tyre"])
    m_chrome = ensure_material_slot(wheel_obj, mats["chrome"])
    m_dark = ensure_material_slot(wheel_obj, mats["cast_dark"])
    m_disc = ensure_material_slot(wheel_obj, mats["brushed_alloy"])

    # 1. Chunky tyre profile (inner -X to outer +X, symmetric so v=0.5 is exact tread center)
    # In proportion to the tyre, so small tyres (the cockpit's) keep the same shape as big ones:
    # h is the sidewall's height; the radius only grows from the bead to the tread, the sidewall
    # bulges just past the tread's edge, and the tread is flat across its middle 62%
    h = radius - rim
    inner = [
        (rim + 0.04 * h, -0.92 * hw),
        (rim + 0.18 * h, -1.00 * hw),
        (rim + 0.50 * h, -1.03 * hw),
        (rim + 0.80 * h, -0.99 * hw),
        (radius - 0.05 * h, -0.90 * hw),
        (radius - 0.01 * h, -0.78 * hw),
        (radius, -0.62 * hw),
    ]
    tyre_profile = inner + [(radius, 0.0)] + [(r, -x) for r, x in reversed(inner)]
    bm_tyre = bmesh.new()
    uv_t = bm_tyre.loops.layers.uv.verify()
    add_lathe_x_to_bm(bm_tyre, uv_t, tyre_profile, segments=64, mat_index=0, uv_mode="tyre")
    tyre_part = create_mesh_object(f"{name}_tyre_tmp", bm_tyre, mats["tyre"], location=location, smooth=True)

    # 2. Inner barrel + stepped outer dish + backing disc
    bm_barrel = bmesh.new()
    uv_b = bm_barrel.loops.layers.uv.verify()
    barrel_profile = [
        (rim + 0.006, -hw + 0.010),
        (rim - 0.002, -hw + 0.020),
        (rim - 0.008, 0.0),
        (rim - 0.004, hw - 0.032),
        (rim * 0.28, hw - 0.038),
        (0.0, hw - 0.038),
    ]
    add_lathe_x_to_bm(bm_barrel, uv_b, barrel_profile, segments=48, mat_index=0)
    barrel_part = create_mesh_object(f"{name}_barrel_tmp", bm_barrel, mats["cast_dark"], location=location, smooth=True)

    # 3. Polished outer rim lip & stepped dish
    bm_lip = bmesh.new()
    uv_l = bm_lip.loops.layers.uv.verify()
    lip_profile = [
        (rim * 0.88, hw - 0.032),
        (rim * 0.94, hw - 0.020),
        (rim + 0.004, hw - 0.015),
        (rim + 0.008, hw - 0.006),
        (rim + 0.004, hw - 0.002),
        (rim - 0.008, hw - 0.006),
        (rim - 0.012, hw - 0.018),
    ]
    add_lathe_x_to_bm(bm_lip, uv_l, lip_profile, segments=48, mat_index=0)
    # Domed center hub cap
    # (its dome finishes just inside the tyre's sidewall, not standing out past it)
    cap_profile = [
        (0.0, hw - 0.004),
        (rim * 0.14, hw - 0.006),
        (rim * 0.22, hw - 0.013),
        (rim * 0.27, hw - 0.024),
        (rim * 0.30, hw - 0.032),
    ]
    add_lathe_x_to_bm(bm_lip, uv_l, cap_profile, segments=32, mat_index=0)
    lip_part = create_mesh_object(f"{name}_lip_tmp", bm_lip, mats["chrome"], location=location, smooth=True)

    # 4. Brake disc behind spokes
    bm_disc = bmesh.new()
    uv_d = bm_disc.loops.layers.uv.verify()
    disc_profile = [
        (rim * 0.34, -0.016),
        (rim * 0.80, -0.016),
        (rim * 0.80, 0.014),
        (rim * 0.34, 0.014),
    ]
    add_lathe_x_to_bm(bm_disc, uv_d, disc_profile, segments=40, mat_index=0)
    disc_part = create_mesh_object(f"{name}_disc_tmp", bm_disc, mats["brushed_alloy"], location=location, smooth=True)

    parts = [tyre_part, barrel_part, lip_part, disc_part]

    # 5. 5 sculpted radial slot-mag spokes + 5 lug nuts
    face_x = hw - 0.025
    for s in range(5):
        a = s * 2.0 * math.pi / 5.0
        spoke_c = Vector(location) + Vector((face_x - 0.004, math.cos(a) * rim * 0.58, math.sin(a) * rim * 0.58))
        spoke = create_rounded_box(
            f"{name}_spoke_{s}",
            spoke_c,
            (0.011, rim * 0.34, rim * 0.135),
            0.008,
            mats["chrome"],
            segments=2,
            rot_euler=(a, 0.0, 0.0),
        )
        parts.append(spoke)

        na = a + math.pi / 5.0
        nut_c = Vector(location) + Vector((face_x - 0.001, math.cos(na) * rim * 0.19, math.sin(na) * rim * 0.19))
        nut = create_rounded_box(
            f"{name}_nut_{s}",
            nut_c,
            (0.008, 0.009, 0.009),
            0.004,
            mats["chrome"],
            segments=1,
            rot_euler=(na, 0.0, 0.0),
        )
        parts.append(nut)

    join_into_target(wheel_obj, parts)
    return wheel_obj


def build_tub(mats):
    """Lofted stunt-car tub (two-tone red body + white top deck) with nose grill & cockpit opening."""
    # Exact sections from car_model.cpp (cm)
    sections = [
        (-152.0, 20.0, -24.0, -2.0),
        (-128.0, 27.0, -27.0, 6.0),
        (-85.0, 31.0, -29.0, 14.0),
        (-35.0, 33.0, -30.0, 18.0),
        (20.0, 33.0, -30.0, 23.0),
        (58.0, 30.0, -30.0, 18.0),
        (100.0, 25.0, -29.0, 10.0),
        (145.0, 17.0, -26.0, 0.0),
        (170.0, 8.0, -21.0, -9.0),
    ]

    corner = 5
    ring_len = 4 * (corner + 1)

    def make_ring(zg, hw, bot, top):
        hy = (top - bot) * 0.5
        cy = (top + bot) * 0.5
        rad = min(min(hw, hy) * 0.9, 11.0)
        cx = [hw - rad, -(hw - rad), -(hw - rad), hw - rad]
        cy_arr = [hy - rad, hy - rad, -(hy - rad), -(hy - rad)]
        ring = []
        for c in range(4):
            for s in range(corner + 1):
                a = (c + s / corner) * (math.pi * 0.5)
                xg = cx[c] + rad * math.cos(a)
                yg = cy + cy_arr[c] + rad * math.sin(a)
                ring.append(g2b(xg, yg, zg))
        return ring

    raw_rings = [make_ring(*sec) for sec in sections]
    # Catmull-Rom smooth along the length
    steps = 5
    smoothed_lines = [catmull_rom([r[k] for r in raw_rings], steps) for k in range(ring_len)]
    n_along = len(smoothed_lines[0])

    # Deck spans indices 2 .. 2*(corner+1)-1 (= 2..11 inclusive, 10 points)
    deck_start = 2
    deck_count = 2 * (corner + 1) - 3

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()

    tub_obj = create_mesh_object("Tub", bm, mats["paint_body"], smooth=True)
    m_body = ensure_material_slot(tub_obj, mats["paint_body"])
    m_deck = ensure_material_slot(tub_obj, mats["paint_deck"])

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    grid = [[bm.verts.new(smoothed_lines[k][j]) for k in range(ring_len)] for j in range(n_along)]

    deck_end = deck_start + deck_count - 1
    for j in range(n_along - 1):
        v0 = j / (n_along - 1)
        v1 = (j + 1) / (n_along - 1)
        for k in range(ring_len):
            k_next = (k + 1) % ring_len
            u0 = k / ring_len
            u1 = (k + 1) / ring_len
            f = bm.faces.new((grid[j][k], grid[j + 1][k], grid[j + 1][k_next], grid[j][k_next]))
            is_deck = deck_start <= k < deck_end
            f.material_index = m_deck if is_deck else m_body
            f.loops[0][uv_layer].uv = (u0, v0)
            f.loops[1][uv_layer].uv = (u0, v1)
            f.loops[2][uv_layer].uv = (u1, v1)
            f.loops[3][uv_layer].uv = (u1, v0)

    # Cap front & rear ends
    for end_ring, rev in ((grid[0], True), (grid[-1], False)):
        verts = list(reversed(end_ring)) if rev else end_ring
        f = bm.faces.new(verts)
        f.material_index = m_body
        for lp in f.loops:
            lp[uv_layer].uv = (0.5, 0.5)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(tub_obj.data)
    bm.free()

    parts = [tub_obj]

    # Cockpit opening padded coaming ring & dark interior
    coam_corner = 6
    hx, hz = 24.0, 22.0
    rad = 9.0
    cx = [hx - rad, -(hx - rad), -(hx - rad), hx - rad]
    cz = [hz - rad, hz - rad, -(hz - rad), -(hz - rad)]
    rim_pts = []
    hole_pts = []
    for c in range(4):
        for s in range(coam_corner + 1):
            a = (c + s / coam_corner) * (math.pi * 0.5)
            rx = cx[c] + rad * math.cos(a)
            rz = cz[c] + rad * math.sin(a)
            zg = -12.0 + rz
            top = 18.0 + (zg + 35.0) / 55.0 * 5.0
            rim_pts.append(g2b(rx, top + 0.8, zg))
            hole_pts.append(g2b(rx * 0.96, top + 0.3, -12.0 + rz * 0.96))
    rim_pts.append(rim_pts[0])
    parts.append(create_swept_tube("CockpitCoaming", rim_pts, 0.022, 0.022, sides=10, mat=mats["padding_vinyl"]))

    bm_hole = bmesh.new()
    uv_h = bm_hole.loops.layers.uv.verify()
    h_verts = [bm_hole.verts.new(p) for p in hole_pts]
    f_hole = bm_hole.faces.new(h_verts)
    for lp in f_hole.loops:
        lp[uv_h].uv = (0.5, 0.5)
    parts.append(create_mesh_object("CockpitWell", bm_hole, mats["plain_soot"], smooth=False))

    # Carbon seat back & headrest
    parts.append(create_rounded_box("SeatBack", g2b(0, 30, -26), (0.17, 0.03, 0.14), 0.025, mats["carbon_aero"]))

    # Side carbon aero panels
    for s in (-1, 1):
        parts.append(
            create_rounded_box(
                f"SidePanel_{s}",
                g2b(s * 33.4, -3.0, -25.0),
                (0.008, 0.35, 0.11),
                0.005,
                mats["carbon_aero"],
                segments=1,
            )
        )

    # Steering wheel & column
    sw_pts = []
    for i in range(37):
        a = i * 2.0 * math.pi / 36.0
        sw_pts.append(g2b(8.5 * math.cos(a), 31.0 + 8.5 * math.sin(a) * 0.95, 18.0 + 8.5 * math.sin(a) * 0.3))
    parts.append(create_swept_tube("SteeringWheel", sw_pts, 0.013, 0.013, sides=10, mat=mats["rubber_black"]))
    parts.append(create_swept_tube("SteeringColumn", [g2b(0, 31, 18.5), g2b(0, 24, 40)], 0.012, 0.012, sides=10, mat=mats["brushed_steel"]))

    # Propshaft tunnel
    parts.append(create_swept_tube("Propshaft", [g2b(0, 7, 64), g2b(0, -16, -110)], 0.030, 0.030, sides=12, mat=mats["brushed_steel"]))

    # Nose radiator core tucked neatly inside the nose cone
    parts.append(create_rounded_box("RadiatorCore", g2b(0, -13.0, 145.0), (0.105, 0.020, 0.055), 0.008, mats["cast_dark"]))
    return parts


def build_driver(mats):
    parts = []
    # Helmet shell + stripe + dark visor
    parts.append(create_ellipsoid("DriverHelmet", g2b(0, 47, -8), (0.12, 0.135, 0.13), mats["paint_helmet"], u_seg=28, v_seg=18))

    # Helmet stripe along top arc
    bm_st = bmesh.new()
    uv_st = bm_st.loops.layers.uv.verify()
    nu, nv = 20, 3
    grid = []
    for j in range(nv + 1):
        side = (j / nv - 0.5) * 0.20
        row = []
        for i in range(nu + 1):
            a = -0.15 + (i / nu) * math.pi * 0.92
            p = g2b(
                math.sin(side) * 12.15,
                47.0 + math.sin(a) * 13.12 * math.cos(side),
                -8.0 - math.cos(a) * 13.62 * math.cos(side),
            )
            row.append(bm_st.verts.new(p))
        grid.append(row)
    for j in range(nv):
        for i in range(nu):
            f = bm_st.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
            for lp in f.loops:
                lp[uv_st].uv = (0.5, 0.5)
    parts.append(create_mesh_object("DriverHelmetStripe", bm_st, mats["paint_helmet_stripe"], smooth=True))

    # Curved visor
    bm_v = bmesh.new()
    uv_v = bm_v.loops.layers.uv.verify()
    v_nu, v_nv = 20, 8
    v_grid = []
    for j in range(v_nv + 1):
        ev = -0.25 + (j / v_nv) * 0.55
        row = []
        for i in range(v_nu + 1):
            au = (i / v_nu - 0.5) * 2.3
            p = g2b(
                math.sin(au) * math.cos(ev) * 12.4,
                47.0 + math.sin(ev) * 13.35,
                -8.0 + math.cos(au) * math.cos(ev) * 13.9,
            )
            row.append(bm_v.verts.new(p))
        v_grid.append(row)
    for j in range(v_nv):
        for i in range(v_nu):
            f = bm_v.faces.new((v_grid[j][i], v_grid[j][i + 1], v_grid[j + 1][i + 1], v_grid[j + 1][i]))
            for lp in f.loops:
                lp[uv_v].uv = (0.5, 0.5)
    parts.append(create_mesh_object("DriverVisor", bm_v, mats["visor_dark"], smooth=True))

    # Torso, arms, gloves
    parts.append(create_rounded_box("DriverTorso", g2b(0, 26, -14), (0.15, 0.09, 0.08), 0.06, mats["padding_suit"]))
    for s in (-1, 1):
        arm_pts = [g2b(s * 13, 29, -12), g2b(s * 17, 22, 0), g2b(s * 12, 27, 12), g2b(s * 8, 31, 17)]
        parts.append(
            create_swept_tube(
                f"DriverArm_{s}", arm_pts, 0.034, 0.028, sides=12, mat=mats["padding_suit"], smooth_steps=4
            )
        )
        parts.append(create_ellipsoid(f"DriverGlove_{s}", g2b(s * 8, 31, 17), (0.028, 0.032, 0.028), mats["rubber_black"], 12, 8))

    return parts


def build_rollcage_and_bumpers(mats):
    parts = []
    cage_r = 0.022
    # Main rear hoop & front hoop
    rear_hoop = [g2b(-30, 16, -33), g2b(-29, 52, -35), g2b(-22, 70, -36), g2b(22, 70, -36), g2b(29, 52, -35), g2b(30, 16, -33)]
    front_hoop = [g2b(-32, 21, 40), g2b(-30, 50, 41), g2b(-23, 69, 42), g2b(23, 69, 42), g2b(30, 50, 41), g2b(32, 21, 40)]
    parts.append(create_swept_tube("CageRearHoop", rear_hoop, cage_r, cage_r, sides=12, mat=mats["paint_cage"], smooth_steps=8))
    parts.append(create_swept_tube("CageFrontHoop", front_hoop, cage_r, cage_r, sides=12, mat=mats["paint_cage"], smooth_steps=8))

    for s in (-1, 1):
        parts.append(create_swept_tube(f"CageTopRail_{s}", [g2b(s * 23.5, 69.6, -36), g2b(s * 23.5, 69.2, 42)], cage_r, cage_r, 12, mats["paint_cage"]))
        parts.append(create_swept_tube(f"CageRearStay_{s}", [g2b(s * 24, 66, -37), g2b(s * 21, 7, -120)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"]))
        parts.append(create_swept_tube(f"CageFrontStay_{s}", [g2b(s * 31.5, 22, 41), g2b(s * 28.5, 8, 62), g2b(s * 26.0, -8, 118), g2b(s * 24.0, 10, 122)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"], cap_start=True, cap_end=True))
        nerf = [g2b(s * 31, -10, -100), g2b(s * 37, -7, -84), g2b(s * 37.5, -6, 0), g2b(s * 37, -7, 50), g2b(s * 30.5, -10, 64)]
        parts.append(create_swept_tube(f"NerfBar_{s}", nerf, 0.020, 0.020, 12, mats["chrome"], smooth_steps=6))

    parts.append(create_swept_tube("CageDiagonal", [g2b(-28, 20, -33.5), g2b(23, 68, -36)], cage_r * 0.9, cage_r * 0.9, 12, mats["paint_cage"]))
    parts.append(create_swept_tube("HeadrestPad", [g2b(-14, 69.5, -36), g2b(14, 69.5, -36)], 0.040, 0.040, 14, mats["padding_vinyl"], cap_start=True, cap_end=True))

    # Front & rear tubular chrome stunt bumpers
    front_bumper = [g2b(-15, -17, 160), g2b(-12, -15, 175), g2b(0, -14, 178), g2b(12, -15, 175), g2b(15, -17, 160)]
    rear_bumper = [g2b(-22, -14, -146), g2b(-20, -10, -160), g2b(0, -9, -164), g2b(20, -10, -160), g2b(22, -14, -146)]
    parts.append(create_swept_tube("FrontBumper", front_bumper, 0.018, 0.018, 12, mats["chrome"], smooth_steps=6, cap_start=True, cap_end=True))
    parts.append(create_swept_tube("RearBumper", rear_bumper, 0.018, 0.018, 12, mats["chrome"], smooth_steps=6, cap_start=True, cap_end=True))

    # Glowing tail lights
    for s in (-1, 1):
        parts.append(create_ellipsoid(f"TailLight_{s}", g2b(s * 10, -4, -151.5), (0.032, 0.012, 0.020), mats["glow"], 12, 8))

    return parts


def build_spoiler(mats):
    """Low, wide inverted NACA aerofoil rear spoiler, 12 cm above the rear tyres (raised 7 cm on 2026-12-14)."""
    parts = []
    chord = 34.0
    span = 81.0
    lead = -112.0
    tilt = 0.22
    rear_wheel_top_y = -40.5 + 29.0 * 2.0 + 12.0  # -11.5 + 29 + 12 = 29.5 cm
    base = rear_wheel_top_y

    def aerofoil_ring(xg):
        ring = []
        n = 28
        for k in range(n):
            a = k * 2.0 * math.pi / n
            s = 0.5 * (1.0 + math.cos(a))
            thick = 5.0 * 0.13 * chord * (
                0.2969 * math.sqrt(s) - 0.126 * s - 0.3516 * s * s + 0.2843 * s ** 3 - 0.1036 * s ** 4
            )
            camber = -0.05 * chord * 4.0 * s * (1.0 - s)
            yg = camber + (thick if k < n // 2 else -thick)
            along = s * chord
            ring.append(g2b(xg, base + yg + along * math.sin(tilt), lead - along * math.cos(tilt)))
        return ring

    left_ring = aerofoil_ring(-span)
    right_ring = aerofoil_ring(span)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    v_l = [bm.verts.new(p) for p in left_ring]
    v_r = [bm.verts.new(p) for p in right_ring]
    n = len(left_ring)
    for k in range(n):
        k_next = (k + 1) % n
        f = bm.faces.new((v_l[k], v_r[k], v_r[k_next], v_l[k_next]))
        f.loops[0][uv_layer].uv = (0.0, k / n)
        f.loops[1][uv_layer].uv = (1.0, k / n)
        f.loops[2][uv_layer].uv = (1.0, (k + 1) / n)
        f.loops[3][uv_layer].uv = (0.0, (k + 1) / n)
    bm.faces.new(list(reversed(v_l)))
    bm.faces.new(v_r)
    parts.append(create_mesh_object("SpoilerWing", bm, mats["paint_body"], smooth=True))

    # Trailing-edge Gurney lip
    te = g2b(0.0, base + chord * math.sin(tilt) + 1.2, lead - chord * math.cos(tilt) + 0.4)
    parts.append(create_rounded_box("SpoilerGurney", te, ((span - 0.5) / 100.0, 0.0035, 0.013), 0.003, mats["carbon_aero"], segments=1))

    # End plates & mounting pylons
    for s in (-1, 1):
        ep_c = g2b(s * (span + 0.8), base + 3.0, lead - chord * 0.5 - 1.0)
        parts.append(create_rounded_box(f"SpoilerEndplate_{s}", ep_c, (0.007, chord * 0.005 + 0.020, 0.045), 0.005, mats["paint_body"], segments=2))
        # (reaching down to the tail at the same place as before the wing was raised)
        pylon_c = g2b(s * 16.0, base - 12.5, lead - chord * 0.5)
        parts.append(create_rounded_box(f"SpoilerPylon_{s}", pylon_c, (0.010, 0.080, 0.135), 0.008, mats["carbon_aero"], segments=1))

    return parts


def build_engine_and_flames(mats):
    """Exposed supercharged V8 with blower, 8 chrome velocity stacks, belt drive & side-swept headers."""
    parts = []
    flames = []

    # Engine block, rocker covers, ribbed blower, injector plate
    parts.append(create_rounded_box("EngineBlock", g2b(0, 14, 95), (0.15, 0.30, 0.09), 0.035, mats["cast_iron"]))
    for s in (-1, 1):
        parts.append(
            create_rounded_box(
                f"RockerCover_{s}",
                g2b(s * 10.5, 25, 95),
                (0.055, 0.27, 0.032),
                0.020,
                mats["cast_rocker"],
                rot_euler=(0.0, s * 0.5, 0.0),
            )
        )
        parts.append(create_rounded_box(f"HeaderFlange_{s}", g2b(s * 15.5, 10, 95), (0.012, 0.28, 0.035), 0.008, mats["brushed_alloy"], segments=1))

    parts.append(create_rounded_box("BlowerCase", g2b(0, 30, 93), (0.085, 0.19, 0.050), 0.020, mats["brushed_alloy"]))
    for i in range(6):
        parts.append(create_rounded_box(f"BlowerRib_{i}", g2b(0, 30, 77.0 + i * 6.4), (0.090, 0.005, 0.054), 0.004, mats["brushed_alloy"], segments=1))
    parts.append(create_rounded_box("InjectorPlate", g2b(0, 36.5, 93), (0.095, 0.14, 0.016), 0.010, mats["brushed_alloy"]))

    # 8 flared chrome velocity stacks + dark bores
    stack_profile = [
        (0.019, 0.000),
        (0.018, 0.040),
        (0.022, 0.060),
        (0.029, 0.070),
        (0.026, 0.074),
        (0.016, 0.068),
        (0.014, 0.015),
    ]
    for row in range(4):
        for s in (-1, 1):
            at = g2b(s * 4.6, 38.0, 84.0 + row * 6.0)
            parts.append(create_lathe_axis(f"Stack_{row}_{s}", stack_profile, at, (0, 0, 1), 16, mats["chrome"]))
            parts.append(create_swept_tube(f"StackBore_{row}_{s}", [at + Vector((0, 0, 0.015)), at + Vector((0, 0, 0.066))], 0.014, 0.014, 12, mats["plain_soot"], cap_start=True))

    # Front belt drive pulleys + drive belt
    pulley_upper = [(0.0, 0.0), (0.055, 0.0), (0.055, 0.025), (0.0, 0.025)]
    pulley_lower = [(0.0, 0.0), (0.050, 0.0), (0.050, 0.025), (0.0, 0.025)]
    parts.append(create_lathe_axis("PulleyUpper", pulley_upper, g2b(0, 30, 112), (0, -1, 0), 24, mats["brushed_alloy"]))
    parts.append(create_lathe_axis("PulleyLower", pulley_lower, g2b(0, 12, 126), (0, -1, 0), 24, mats["brushed_alloy"]))
    for s in (-1, 1):
        parts.append(create_swept_tube(f"DriveBelt_{s}", [g2b(s * 5.6, 30, 113), g2b(s * 5.2, 12, 127)], 0.009, 0.009, 8, mats["rubber_black"]))

    # Distributor + 8 red spark plug wires + 8 side-swept exhaust headers + flame Empties
    parts.append(create_swept_tube("Distributor", [g2b(0, 22, 64), g2b(0, 28, 64)], 0.022, 0.024, 12, mats["cast_dark"], cap_end=True))
    flame_idx = 1
    for s in (-1, 1):
        for i in range(4):
            wire_pts = [g2b(0, 26, 64), g2b(s * 7.0, 25, 72.0 + i * 4.0), g2b(s * 14.0, 21, 78.0 + i * 14.0)]
            parts.append(create_swept_tube(f"PlugWire_{s}_{i}", wire_pts, 0.0045, 0.0045, 6, mats["rubber_wire"], smooth_steps=4))

            zg = 74.0 + i * 14.0
            pipe_ctrl = [
                g2b(s * 14.5, 10.0, zg),
                g2b(s * 21.0, 11.0, zg),
                g2b(s * 26.0, 17.0, zg - 3.0),
                g2b(s * (28.0 + i * 0.4), 27.0, zg - 10.0),
                g2b(s * (29.0 + i * 0.5), 38.0 + i * 1.0, zg - 19.0),
            ]
            parts.append(
                create_swept_tube(
                    f"ExhaustHeader_{s}_{i}",
                    pipe_ctrl,
                    0.020,
                    0.027,
                    14,
                    mats["exhaust"],
                    smooth_steps=6,
                    uv_mode="exhaust",
                )
            )
            smooth_p = catmull_rom(pipe_ctrl, 6)
            end = smooth_p[-1]
            direction = (smooth_p[-1] - smooth_p[-2]).normalized()
            parts.append(
                create_swept_tube(
                    f"ExhaustBore_{s}_{i}",
                    [end - direction * 0.032, end - direction * 0.001],
                    0.023,
                    0.024,
                    12,
                    mats["plain_soot"],
                    cap_start=True,
                )
            )

            empty = bpy.data.objects.new(f"flame_{flame_idx}", None)
            empty.empty_display_type = "SINGLE_ARROW"
            empty.empty_display_size = 0.08
            empty.location = end - direction * 0.008
            empty.rotation_mode = "QUATERNION"
            empty.rotation_quaternion = direction.to_track_quat("Z", "Y")
            empty["scr_radius"] = 0.025
            bpy.context.collection.objects.link(empty)
            flames.append(empty)
            flame_idx += 1

    return parts, flames


def build_suspension(mats):
    """4-corner wishbones, live rear axle, uprights, coil-overs with helical springs & gold calipers."""
    parts = []
    wheel_configs = [
        ("FL", (-60.0, -16.5, 128.0), 24.0, True),
        ("FR", (60.0, -16.5, 128.0), 24.0, True),
        ("RL", (-59.0, -11.5, -128.0), 29.0, False),
        ("RR", (59.0, -11.5, -128.0), 29.0, False),
    ]

    for tag, (cx, cy, cz), wr, is_front in wheel_configs:
        s = -1.0 if cx < 0 else 1.0
        hub = s * (41.0 if is_front else 37.0)
        if is_front:
            parts.append(create_swept_tube(f"LowerWishbone_{tag}", [g2b(s * 26, -24, cz - 16), g2b(hub, cy - 7, cz), g2b(s * 26, -24, cz + 14)], 0.013, 0.013, 8, mats["brushed_steel"], cap_start=True, cap_end=True))
            parts.append(create_swept_tube(f"UpperWishbone_{tag}", [g2b(s * 25, -4, cz - 13), g2b(hub, cy + 8, cz), g2b(s * 24, -4, cz + 11)], 0.012, 0.012, 8, mats["brushed_steel"], cap_start=True, cap_end=True))
            parts.append(create_rounded_box(f"Upright_{tag}", g2b(hub - s * 1.5, cy, cz), (0.020, 0.030, 0.090), 0.012, mats["cast_iron"], segments=2))
            parts.append(create_swept_tube(f"StubAxle_{tag}", [g2b(hub - s * 2, cy, cz), g2b(hub + s * 4, cy, cz)], 0.022, 0.022, 12, mats["brushed_steel"], cap_start=True, cap_end=True))
        else:
            parts.append(create_swept_tube(f"RearAxle_{tag}", [g2b(s * 18, cy, cz), g2b(hub + s * 4, cy, cz)], 0.032, 0.032, 14, mats["cast_iron"], cap_start=True, cap_end=True))
            parts.append(create_swept_tube(f"TrailingLink_{tag}", [g2b(s * 22, -22, cz + 30), g2b(s * 30, cy - 6, cz + 2)], 0.014, 0.014, 8, mats["brushed_steel"], cap_start=True, cap_end=True))

        # Coil-over damper + rod + helical yellow spring
        top = g2b(s * 24.0, 10.0 if is_front else 12.0, cz + (-6.0 if is_front else 8.0))
        bottom = g2b(hub - s * 4.0, cy - 2.0, cz + (-2.0 if is_front else 4.0))
        along = (bottom - top).normalized()
        length = (bottom - top).length
        parts.append(create_swept_tube(f"DamperBody_{tag}", [top, top + along * (length * 0.55)], 0.017, 0.017, 10, mats["cast_dark"], cap_start=True, cap_end=True))
        parts.append(create_swept_tube(f"DamperRod_{tag}", [top + along * (length * 0.50), bottom], 0.008, 0.008, 8, mats["chrome"], cap_end=True))

        side_v = along.cross(Vector((0, 1, 0))).normalized()
        other_v = along.cross(side_v).normalized()
        coil_pts = []
        n_coil = 7 * 14
        for k in range(n_coil + 1):
            t = k / n_coil
            a = k * 2.0 * math.pi / 14.0
            p = top + along * (length * (0.12 + 0.78 * t)) + (side_v * math.cos(a) + other_v * math.sin(a)) * 0.030
            coil_pts.append(p)
        parts.append(create_swept_tube(f"Spring_{tag}", coil_pts, 0.006, 0.006, 6, mats["paint_spring"]))

        # Gold brake caliper
        cal_c = g2b(cx - s * 3.0, cy + wr * 0.42, cz - wr * 0.25)
        parts.append(create_rounded_box(f"Caliper_{tag}", cal_c, (0.022, 0.045, 0.030), 0.010, mats["paint_caliper"], segments=2))

    # Rear differential housing
    parts.append(create_ellipsoid("Differential", g2b(0, -11.5, -128), (0.11, 0.10, 0.10), mats["cast_iron"], 20, 12))
    return parts


def setup_preview_and_render(wheel_front, wheel_rear):
    """Add temporary mirrored left wheels, ground plane, studio lights, and render 4 views."""
    # Mirrored left wheels for visual preview only (never saved to car.blend/car.glb)
    for src, loc, tag in (
        (wheel_front, (-0.60, -1.28, -0.165), "L_Front"),
        (wheel_rear, (-0.59, 1.28, -0.115), "L_Rear"),
    ):
        dup = bpy.data.objects.new(f"PreviewWheel_{tag}", src.data)
        dup.location = loc
        dup.scale = (-1.0, 1.0, 1.0)
        bpy.context.collection.objects.link(dup)

    # Matte asphalt-like ground plane at Z = -0.405
    ground_mat = make_material("preview_ground", 0x3A3D42, metallic=0.0, roughness=0.85)
    bpy.ops.mesh.primitive_plane_add(size=18.0, location=(0.0, 0.0, -0.405))
    ground = bpy.context.active_object
    ground.data.materials.append(ground_mat)

    # Sky world
    world = bpy.data.worlds.new("PreviewWorld")
    bpy.context.scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.38, 0.52, 0.72, 1.0)
        bg.inputs[1].default_value = 0.85

    target = bpy.data.objects.new("PreviewTarget", None)
    target.location = (0.0, 0.0, 0.02)
    bpy.context.collection.objects.link(target)

    def add_light(name, loc, energy, size, color):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.size = size
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        bpy.context.collection.objects.link(lo)
        tr = lo.constraints.new("TRACK_TO")
        tr.target = target
        tr.track_axis = "TRACK_NEGATIVE_Z"
        tr.up_axis = "UP_Y"

    add_light("KeySun", (4.5, -5.0, 5.2), 950.0, 2.5, (1.0, 0.96, 0.90))
    add_light("FillSky", (-4.5, -3.5, 2.8), 320.0, 4.0, (0.82, 0.90, 1.0))
    add_light("RimBack", (-2.0, 5.2, 3.4), 520.0, 2.2, (1.0, 0.98, 0.94))

    cam_data = bpy.data.cameras.new("PreviewCam")
    cam_data.lens = 50.0
    cam = bpy.data.objects.new("PreviewCam", cam_data)
    bpy.context.collection.objects.link(cam)
    tr = cam.constraints.new("TRACK_TO")
    tr.target = target
    tr.track_axis = "TRACK_NEGATIVE_Z"
    tr.up_axis = "UP_Y"
    bpy.context.scene.camera = cam

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 40
    try:
        scene.cycles.use_denoising = True
    except Exception:
        pass
    scene.render.resolution_x = 800
    scene.render.resolution_y = 500
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    views = [
        ("preview_front_34.png", (2.65, -3.15, 0.95), (0.0, -0.05, 0.04), 50.0),
        ("preview_rear_34.png", (2.55, 3.05, 0.90), (0.0, 0.15, 0.04), 50.0),
        ("preview_side.png", (4.10, 0.0, 0.12), (0.0, 0.0, 0.02), 55.0),
        ("preview_detail.png", (1.42, -1.75, 0.58), (0.16, -0.95, 0.12), 55.0),
    ]
    for fname, cam_pos, tgt_pos, lens in views:
        target.location = tgt_pos
        cam.location = cam_pos
        cam_data.lens = lens
        scene.render.use_stamp_filename = False  # no folder paths in the previews' metadata
        scene.render.use_stamp_hostname = False
        scene.render.filepath = os.path.join(PREVIEW_DIR, fname)
        bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mats = {
        "paint_body": make_material("paint_body", 0xB01E26, metallic=0.45, roughness=0.35),
        "paint_cage": make_material("paint_cage", 0x6E1317, metallic=0.50, roughness=0.32),
        "paint_deck": make_material("paint_deck", 0xEEEEFA, metallic=0.15, roughness=0.32, fixed_colour=True),
        "paint_helmet": make_material("paint_helmet", 0xF4F4F0, metallic=0.10, roughness=0.22, fixed_colour=True),
        "paint_helmet_stripe": make_material("paint_helmet_stripe", 0xB01E26, metallic=0.45, roughness=0.30),
        "paint_spring": make_material("paint_spring", 0xF2C418, metallic=0.30, roughness=0.35, fixed_colour=True),
        "paint_caliper": make_material("paint_caliper", 0xD8A020, metallic=0.45, roughness=0.35, fixed_colour=True),
        "chrome": make_material("chrome_trim", 0xE4E5E8, metallic=1.0, roughness=0.06),
        "exhaust": make_material("exhaust_headers", 0xDCDDE0, metallic=1.0, roughness=0.10),
        "brushed_alloy": make_material("brushed_alloy", 0xBFC1C4, metallic=1.0, roughness=0.28),
        "brushed_steel": make_material("brushed_steel", 0x9A9CA0, metallic=1.0, roughness=0.35),
        "cast_iron": make_material("cast_iron", 0x525458, metallic=0.90, roughness=0.55),
        "cast_dark": make_material("cast_dark", 0x323438, metallic=1.0, roughness=0.48),
        "cast_rocker": make_material("cast_rocker", 0x8C1218, metallic=0.30, roughness=0.55),
        "tyre": make_material("tyre_rubber", 0x1D1D1F, metallic=0.0, roughness=0.85),
        "carbon_aero": make_material("carbon_aero", 0x1A1B1E, metallic=0.20, roughness=0.30),
        "padding_vinyl": make_material("padding_vinyl", 0x1C1C1E, metallic=0.0, roughness=0.65),
        "padding_suit": make_material("padding_suit", 0x2A3A8C, metallic=0.0, roughness=0.90),
        "rubber_black": make_material("rubber_black", 0x161618, metallic=0.0, roughness=0.60),
        "rubber_wire": make_material("rubber_wire", 0xD02020, metallic=0.0, roughness=0.50),
        "visor_dark": make_material("visor_dark", 0x0E1116, metallic=0.0, roughness=0.04),
        "glow": make_material("glow_taillight", 0xFF2A1A, metallic=0.0, roughness=0.30),
        "plain_soot": make_material("plain_soot", 0x0B0B0B, metallic=0.0, roughness=0.95),
    }

    # Build separate wheel objects at their exact +X locations
    wheel_front = build_wheel("wheel_front", 0.24, 0.32, (0.60, -1.28, -0.165), mats)
    wheel_rear = build_wheel("wheel_rear", 0.29, 0.40, (0.59, 1.28, -0.115), mats)

    # Build body parts & join into a single clean 'car_body' mesh (keeps scene tidy & fast)
    body_parts = []
    body_parts.extend(build_tub(mats))
    body_parts.extend(build_driver(mats))
    body_parts.extend(build_rollcage_and_bumpers(mats))
    body_parts.extend(build_spoiler(mats))
    eng_parts, _flames = build_engine_and_flames(mats)
    body_parts.extend(eng_parts)
    body_parts.extend(build_suspension(mats))

    car_body = body_parts[0]
    car_body.name = "car_body"
    join_into_target(car_body, body_parts[1:])

    # Clean save & export BEFORE adding preview cameras/lights/floor/mirrored wheels
    bpy.ops.wm.save_as_mainfile(filepath=BLEND_PATH)
    bpy.ops.export_scene.gltf(
        filepath=GLB_PATH,
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_normals=True,
        export_texcoords=True,
        export_extras=True,
        export_materials="EXPORT",
        export_cameras=False,
        export_lights=False,
        export_animations=False,
    )

    setup_preview_and_render(wheel_front, wheel_rear)


if __name__ == "__main__":
    main()
