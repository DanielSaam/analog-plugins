"""Flow design language - GUI assets for FlowVocalStrip.

Renders, with Blender/Cycles, everything the plugin GUI shows as an image:

  panel.jpg            the whole front panel at 2x, built from the editor layout:
                       blue anodised brushed aluminium, raised module plates,
                       screws, meter bezels, LED slots, the fader slot, the logo.
                       With wear: fine scratches, polished spots where hands
                       rest and grip the knobs, grime along edges and screws.
  paint_wear.png       where the silkscreen print is worn (the editor prints the
                       legends itself and lets them wear off with this mask).
  knob_<style>.png     knob filmstrips, one square frame per pointer angle.
  button_<w>x<h>_<on|off>.png   illuminated switches at their base size, 2x.
  fader_cap.png        the output fader cap.

The layout comes from the editor itself, so panel and controls line up:

    xvfb-run -a ./build/tests/plugin/FlowVocalStripTests --dump-layout /tmp/flow-layout.json
    blender -b -P tools/gui-render/flow_assets.py -- /tmp/flow-layout.json plugins/FlowVocalStrip/Assets [what] [samples]

`what` is all (default), panel, knobs, buttons or fader.

Other plugins of the same design family (e.g. BusComp) export a "theme" in their
layout: panel and plate colour, the print accent, the header text (with
"brand": "flow" the header starts with the Flow mark, as on FlowVocalStrip) and extra knob
styles (such as a hero knob with a skirt in the panel's accent). Without one,
the Flow blue theme is used. For those, `what` = all renders only their own knob
styles; the shared ones come from plugins/FlowVocalStrip/Assets. Knobs alone take the
longest (8 styles x 128 frames). Rebuild the plugin afterwards: the images are
embedded with juce_add_binary_data.
"""

import json
import math
import os
import random
import sys
import tempfile

import bmesh
import bpy
from PIL import Image, ImageChops, ImageDraw, ImageFilter

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
LAYOUT_PATH = argv[0] if argv else "/tmp/flow-layout.json"
OUT_DIR = argv[1] if len(argv) > 1 else "plugins/FlowVocalStrip/Assets"
WHAT = argv[2] if len(argv) > 2 else "all"
SAMPLES = int(argv[3]) if len(argv) > 3 else 0  # 0 = per-asset default

FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"
TMP = tempfile.mkdtemp(prefix="flow-assets-")

with open(LAYOUT_PATH) as f:
    L = json.load(f)
BASE_W, BASE_H = L["size"]
PX = 0.01  # Blender units per base pixel

# ---------------------------------------------------------------- palette (as in the approved sample)

NAVY = (0.018, 0.040, 0.095, 1)          # anodised panel
NAVY_DEEP = (0.010, 0.020, 0.048, 1)     # module plates
FLOW_BLUE = (0.035, 0.22, 0.75, 1)       # anodised knob skirt
ICE = (0.30, 0.72, 1.00, 1)              # lamps, logo accent
PAINT = (0.80, 0.82, 0.85, 1)            # silkscreen
GUNMETAL = (0.045, 0.048, 0.055, 1)
BARE_ALU = (0.62, 0.64, 0.68, 1)         # aluminium where the anodising is scratched through

# A plugin's own colour within the design family (see the docstring).
THEME = L.get("theme")
if THEME:
    NAVY = tuple(THEME["panel"]) + (1,)
    NAVY_DEEP = tuple(THEME["plate"]) + (1,)
    ICE = tuple(THEME["accent"]) + (1,)

# ---------------------------------------------------------------- scene helpers


def reset_scene(width, height, samples, transparent):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False  # the distro build has no OpenImageDenoise; supersample instead
    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = transparent
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.render.use_persistent_data = True
    return scene


def node_material(name):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    return mat, nodes, mat.node_tree.links, nodes["Principled BSDF"]


def wear_inputs(nodes, links, wear_image):
    """Scratch / rub / grime channels of the wear map, in screen space (the camera frame)."""
    coords = nodes.new("ShaderNodeTexCoord")
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = wear_image
    tex.interpolation = "Cubic"
    links.new(coords.outputs["Window"], tex.inputs["Vector"])
    sep = nodes.new("ShaderNodeSeparateColor")
    links.new(tex.outputs["Color"], sep.inputs["Color"])
    return sep.outputs[0], sep.outputs[1], sep.outputs[2]


def mix(nodes, links, a, b, fac, kind="RGBA"):
    m = nodes.new("ShaderNodeMix")
    m.data_type = kind
    if kind == "RGBA":
        ia, ib, out = m.inputs[6], m.inputs[7], m.outputs[2]
    else:
        ia, ib, out = m.inputs[2], m.inputs[3], m.outputs[0]
    for socket, value in ((ia, a), (ib, b)):
        if isinstance(value, (tuple, list, float, int)):
            socket.default_value = value
        else:
            links.new(value, socket)
    if isinstance(fac, (float, int)):
        m.inputs[0].default_value = fac
    else:
        links.new(fac, m.inputs[0])
    return out


def scaled(nodes, links, socket, factor):
    m = nodes.new("ShaderNodeMath")
    m.operation = "MULTIPLY"
    m.use_clamp = True
    links.new(socket, m.inputs[0])
    m.inputs[1].default_value = factor
    return m.outputs[0]


def brushed_metal(name, colour, roughness=0.32, streak_scale=(0.6, 90.0, 1.0), spun=False,
                  wear_image=None, edge_wear=0.0):
    """Metal with fine brushing: linear streaks, or concentric (spun) for knob caps.
    wear_image: screen-space wear map (panel). edge_wear: bare aluminium on worn edges (knob skirts)."""
    mat, nodes, links, bsdf = node_material(name)
    bsdf.inputs["Metallic"].default_value = 1.0

    coords = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3.0
    noise.inputs["Detail"].default_value = 8.0
    rough = nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = roughness * 0.75
    rough.inputs["To Max"].default_value = roughness * 1.25
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.08
    bump.inputs["Distance"].default_value = 0.002

    if spun:
        length = nodes.new("ShaderNodeVectorMath")
        length.operation = "LENGTH"
        comb = nodes.new("ShaderNodeCombineXYZ")
        mult = nodes.new("ShaderNodeMath")
        mult.operation = "MULTIPLY"
        mult.inputs[1].default_value = 400.0
        links.new(coords.outputs["Object"], length.inputs[0])
        links.new(length.outputs["Value"], mult.inputs[0])
        links.new(mult.outputs[0], comb.inputs["X"])
        links.new(comb.outputs[0], noise.inputs["Vector"])
        tangent = nodes.new("ShaderNodeTangent")
        tangent.direction_type = "RADIAL"
        tangent.axis = "Z"
        links.new(tangent.outputs[0], bsdf.inputs["Tangent"])
        bsdf.inputs["Anisotropic"].default_value = 0.7
    else:
        mapping = nodes.new("ShaderNodeMapping")
        mapping.inputs["Scale"].default_value = streak_scale
        links.new(coords.outputs["Object"], mapping.inputs["Vector"])
        links.new(mapping.outputs[0], noise.inputs["Vector"])

    links.new(noise.outputs["Fac"], rough.inputs["Value"])
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    base = colour
    rough_out = rough.outputs[0]

    # Fingerprints and smudges: soft blotches of lower or higher roughness.
    smudge = nodes.new("ShaderNodeTexNoise")
    smudge.inputs["Scale"].default_value = 9.0
    smudge.inputs["Detail"].default_value = 3.0
    links.new(coords.outputs["Object"], smudge.inputs["Vector"])
    smudge_ramp = nodes.new("ShaderNodeMapRange")
    smudge_ramp.inputs["From Min"].default_value = 0.55
    smudge_ramp.inputs["From Max"].default_value = 0.75
    links.new(smudge.outputs["Fac"], smudge_ramp.inputs["Value"])
    rough_out = mix(nodes, links, rough_out, roughness * 1.6, scaled(nodes, links, smudge_ramp.outputs[0], 0.35), "FLOAT")

    if wear_image is not None:
        scratch, rub, grime = wear_inputs(nodes, links, wear_image)
        base = mix(nodes, links, base, BARE_ALU, scaled(nodes, links, scratch, 0.25))
        base = mix(nodes, links, base, (0.004, 0.005, 0.007, 1), scaled(nodes, links, grime, 0.85))
        base = mix(nodes, links, base, tuple(min(1.0, c * 1.9) for c in colour[:3]) + (1,), scaled(nodes, links, rub, 0.45))
        rough_out = mix(nodes, links, rough_out, 0.12, scaled(nodes, links, rub, 0.9), "FLOAT")
        rough_out = mix(nodes, links, rough_out, 0.75, scaled(nodes, links, grime, 0.9), "FLOAT")
        rough_out = mix(nodes, links, rough_out, 0.2, scaled(nodes, links, scratch, 0.5), "FLOAT")
        # Scratches are fine grooves.
        groove = nodes.new("ShaderNodeBump")
        groove.invert = True
        groove.inputs["Strength"].default_value = 0.15
        groove.inputs["Distance"].default_value = 0.003
        links.new(scratch, groove.inputs["Height"])
        links.new(bump.outputs[0], groove.inputs["Normal"])
        bump = groove

    if edge_wear > 0:
        geo = nodes.new("ShaderNodeNewGeometry")
        ramp = nodes.new("ShaderNodeMapRange")
        ramp.inputs["From Min"].default_value = 0.52
        ramp.inputs["From Max"].default_value = 0.62
        links.new(geo.outputs["Pointiness"], ramp.inputs["Value"])
        chips = nodes.new("ShaderNodeTexNoise")
        chips.inputs["Scale"].default_value = 60.0
        links.new(coords.outputs["Object"], chips.inputs["Vector"])
        mask = nodes.new("ShaderNodeMath")
        mask.operation = "MULTIPLY"
        mask.use_clamp = True
        links.new(ramp.outputs[0], mask.inputs[0])
        links.new(chips.outputs["Fac"], mask.inputs[1])
        base = mix(nodes, links, base, BARE_ALU, scaled(nodes, links, mask.outputs[0], edge_wear * 2.0))

    if isinstance(base, tuple):
        bsdf.inputs["Base Color"].default_value = base
    else:
        links.new(base, bsdf.inputs["Base Color"])
    links.new(rough_out, bsdf.inputs["Roughness"])
    links.new(bump.outputs[0], bsdf.inputs["Normal"])
    return mat


def satin(name, colour, roughness=0.45, metallic=0.0, coat=0.0, wear_image=None):
    mat, nodes, links, bsdf = node_material(name)
    bsdf.inputs["Base Color"].default_value = colour
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Coat Weight"].default_value = coat
    if wear_image is not None:
        scratch, rub, grime = wear_inputs(nodes, links, wear_image)
        base = mix(nodes, links, colour, BARE_ALU, scaled(nodes, links, scratch, 0.4))
        base = mix(nodes, links, base, (0.004, 0.005, 0.007, 1), scaled(nodes, links, grime, 0.85))
        links.new(base, bsdf.inputs["Base Color"])
        r = mix(nodes, links, roughness, 0.18, scaled(nodes, links, rub, 0.9), "FLOAT")
        r = mix(nodes, links, r, 0.8, scaled(nodes, links, grime, 0.9), "FLOAT")
        links.new(r, bsdf.inputs["Roughness"])
    return mat


def lamp_material(name, lit, colour=(0.20, 0.55, 1.0, 1), themed=False):
    """A lens lamp. The Flow lamp is ice blue; themed lamps glow in the theme accent."""
    mat, _, _, bsdf = node_material(name)
    bsdf.inputs["Roughness"].default_value = 0.18
    bsdf.inputs["Coat Weight"].default_value = 1.0
    if lit:
        bsdf.inputs["Base Color"].default_value = colour
        emission = colour if themed else (colour[0] * 0.5, colour[1] * 0.8, colour[2], 1)
        bsdf.inputs["Emission Color"].default_value = emission
        bsdf.inputs["Emission Strength"].default_value = 2.2
    elif themed:
        bsdf.inputs["Base Color"].default_value = (0.03 + colour[0] * 0.04, 0.03 + colour[1] * 0.04, 0.03 + colour[2] * 0.04, 1)
    else:
        bsdf.inputs["Base Color"].default_value = (0.05, 0.08, 0.11, 1)
    return mat


def finish(obj, mat, bevel=0.0, segments=3, smooth=True):
    obj.data.materials.append(mat)
    if bevel > 0:
        mod = obj.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
    if smooth and obj.type == "MESH":
        for poly in obj.data.polygons:
            poly.use_smooth = True
        if hasattr(obj.data, "use_auto_smooth"):  # Blender < 4.1
            obj.data.use_auto_smooth = True
            obj.data.auto_smooth_angle = math.radians(40)
    return obj


def box(name, size, loc, mat, bevel=0.0, segments=3):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x *= size[0]
        v.co.y *= size[1]
        v.co.z *= size[2]
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = loc
    bpy.context.collection.objects.link(obj)
    return finish(obj, mat, bevel, segments)


def frame_box(name, outer, inner, z0, z1, mat, bevel=0.0):
    """A rectangular frame (outer minus inner), in units: (x0, y0, x1, y1)."""
    ox0, oy0, ox1, oy1 = outer
    ix0, iy0, ix1, iy1 = inner
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    rings = []
    for (x0, y0, x1, y1) in (outer, inner):
        for z in (z0, z1):
            rings.append([bm.verts.new((x, y, z)) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))])
    o_bot, o_top, i_bot, i_top = rings

    def quad_strip(a, b, flip=False):
        for i in range(4):
            j = (i + 1) % 4
            face = (a[i], a[j], b[j], b[i])
            bm.faces.new(face[::-1] if flip else face)

    quad_strip(o_bot, o_top)          # outer wall
    quad_strip(i_top, i_bot)          # inner wall
    quad_strip(o_top, i_top)          # top
    quad_strip(i_bot, o_bot)          # bottom
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return finish(obj, mat, bevel)


def cylinder(name, radius, depth, loc, mat, bevel=0.0, segments=96, knurl=0.0):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=depth)
    if knurl:
        for v in bm.verts:
            r = math.hypot(v.co.x, v.co.y)
            if r > radius * 0.9:
                idx = round(math.atan2(v.co.y, v.co.x) / (2 * math.pi / segments))
                if idx % 2:
                    v.co.x *= 1.0 - knurl
                    v.co.y *= 1.0 - knurl
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = loc
    bpy.context.collection.objects.link(obj)
    return finish(obj, mat, bevel)


_font = None


def text(body, loc, size, mat, align="CENTER", rot=0.0):
    global _font
    if _font is None or _font.name not in bpy.data.fonts:
        _font = bpy.data.fonts.load(FONT_PATH)
    curve = bpy.data.curves.new(type="FONT", name="txt")
    curve.body = body
    curve.font = _font
    curve.size = size
    curve.align_x = align
    curve.align_y = "CENTER"
    curve.extrude = 0.0006
    obj = bpy.data.objects.new("txt_" + body, curve)
    obj.location = loc
    obj.rotation_euler = (0, 0, rot)
    obj.data.materials.append(mat)
    bpy.context.collection.objects.link(obj)
    return obj


def screw(loc, radius, mat_steel, mat_slot, angle_deg, z=0.0, burred=False):
    x, y = loc
    h = radius * 0.35
    cylinder("screw", radius, h, (x, y, z + h / 2), mat_steel, bevel=radius * 0.18, segments=48)
    slot = box("slot", (radius * 1.5, radius * 0.24, h * 0.5), (x, y, z + h * 0.95), mat_slot)
    slot.rotation_euler = (0, 0, math.radians(angle_deg))
    if burred:
        # A screwdriver slipped once: a nick at the slot end.
        nick = box("nick", (radius * 0.35, radius * 0.18, h * 0.4),
                   (x + math.cos(math.radians(angle_deg)) * radius * 0.7, y + math.sin(math.radians(angle_deg)) * radius * 0.7, z + h * 0.95),
                   mat_slot)
        nick.rotation_euler = (0, 0, math.radians(angle_deg + 25))


def area_light(name, loc, rot, size, energy, colour=(1, 1, 1)):
    data = bpy.data.lights.new(name, "AREA")
    data.size = size
    data.energy = energy
    data.color = colour
    obj = bpy.data.objects.new(name, data)
    obj.location = loc
    obj.rotation_euler = rot
    bpy.context.collection.objects.link(obj)


def lights(centre, scale):
    """The sample's lighting, scaled to the scene: soft box above, warm key from the top
    left, cool rim from the right. scale = scene width / sample panel width."""
    cx, cy = centre
    world = bpy.data.worlds.new("world")
    bpy.context.scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.20, 0.22, 0.26, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35
    e = scale * scale
    area_light("softbox", (cx, cy, 14 * scale), (0, 0, 0), 22 * scale, 1600 * e)
    area_light("key", (cx - 9 * scale, cy + 7 * scale, 9 * scale), (math.radians(-38), math.radians(-40), 0), 6 * scale, 2200 * e, (1.0, 0.97, 0.92))
    area_light("rim", (cx + 10 * scale, cy - 4 * scale, 5 * scale), (math.radians(50), math.radians(55), 0), 4 * scale, 700 * e, (0.75, 0.85, 1.0))


def camera(centre, ortho_scale, z=20.0):
    data = bpy.data.cameras.new("cam")
    data.type = "ORTHO"
    data.ortho_scale = ortho_scale
    cam = bpy.data.objects.new("cam", data)
    cam.location = (centre[0], centre[1], z)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam


def shadow_catcher(size):
    bpy.ops.mesh.primitive_plane_add(size=size, location=(0, 0, 0))
    plane = bpy.context.object
    plane.is_shadow_catcher = True
    return plane


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def downsample(src, dst, size, fade_edges=False, fade_margin=0):
    """Supersampled render -> final size (Lanczos), optionally fading alpha towards the frame edge
    so a shadow never ends in a hard line."""
    img = Image.open(src).convert("RGBA")
    img = img.resize(size, Image.LANCZOS)
    if fade_edges:
        w, h = img.size
        mask = Image.new("L", img.size, 0)
        d = ImageDraw.Draw(mask)
        d.ellipse((w * 0.04, h * 0.04, w * 0.96, h * 0.96), fill=255)
        mask = mask.filter(ImageFilter.GaussianBlur(w * 0.04))
        img.putalpha(ImageChops.multiply(img.getchannel("A"), mask))
    if fade_margin:
        # Rectangular parts: keep the part and the inner half of the margin, fade the rest.
        w, h = img.size
        m = fade_margin
        mask = Image.new("L", img.size, 0)
        ImageDraw.Draw(mask).rectangle((m * 0.75, m * 0.75, w - m * 0.75, h - m * 0.75), fill=255)
        mask = mask.filter(ImageFilter.GaussianBlur(m * 0.25))
        img.putalpha(ImageChops.multiply(img.getchannel("A"), mask))
    img.save(dst, optimize=True)
    return img


# ---------------------------------------------------------------- wear maps


def rect(r):
    return r[0], r[1], r[0] + r[2], r[1] + r[3]


def make_wear_maps(scale=2):
    """Wear map for the panel render (R scratches, G rubbed/polished, B grime), and the
    matching paint wear mask for the silkscreen print the editor draws."""
    rng = random.Random(1977)
    W, H = BASE_W * scale, BASE_H * scale
    scratch = Image.new("L", (W, H), 0)
    rub = Image.new("L", (W, H), 0)
    grime = Image.new("L", (W, H), 0)
    ds, dr, dg = ImageDraw.Draw(scratch), ImageDraw.Draw(rub), ImageDraw.Draw(grime)

    def line(d, x, y, angle, length, value, width=1):
        d.line((x, y, x + math.cos(angle) * length, y + math.sin(angle) * length), fill=value, width=width)

    # Scratches all over: many short ones, some long hairlines.
    # Kept subtle on purpose: they should be found on a second look, not seen first.
    for _ in range(160):
        line(ds, rng.uniform(0, W), rng.uniform(0, H), rng.uniform(0, math.pi), rng.uniform(3, 14) * scale, rng.randint(10, 40))
    for _ in range(4):
        line(ds, rng.uniform(0, W), rng.uniform(0, H), rng.gauss(0.1, 0.5), rng.uniform(60, 180) * scale, rng.randint(8, 22))

    # Around each knob: rings and fingernails leave tangential scratches, fingers polish an annulus.
    for k in L["knobs"]:
        cx, cy = k["centre"][0] * scale, k["centre"][1] * scale
        r = k["radius"] * scale
        for _ in range(2):
            a = rng.uniform(0, 2 * math.pi)
            rr = r * rng.uniform(1.02, 1.35)
            length = rng.uniform(0.1, 0.35)
            ds.arc((cx - rr, cy - rr, cx + rr, cy + rr), math.degrees(a), math.degrees(a + length), fill=rng.randint(12, 35))
        for _ in range(5):
            a = rng.uniform(0, 360)
            rr = r * rng.uniform(1.05, 1.25)
            dr.arc((cx - rr, cy - rr, cx + rr, cy + rr), a, a + rng.uniform(40, 110), fill=rng.randint(90, 170), width=int(r * 0.22))

    # Switches: thumbs polish the plate around them and leave some grime at the bezel.
    for b in L["buttons"]:
        x0, y0, x1, y1 = (v * scale for v in rect(b["rect"]))
        dr.ellipse((x0 - 6 * scale, y0 - 4 * scale, x1 + 6 * scale, y1 + 6 * scale), fill=rng.randint(60, 110))
        dg.rectangle((x0 - 2 * scale, y0 - 2 * scale, x1 + 2 * scale, y1 + 2 * scale), outline=150, width=2 * scale)

    # The fader: the slot surround is polished by fingers along its travel.
    if "fader" in L:
        fx, fy, fw, fh = L["fader"]["rect"]
        cxf = (fx + fw / 2) * scale
        dr.rectangle((cxf - 26 * scale, L["fader"]["top"] * scale, cxf + 26 * scale, L["fader"]["bottom"] * scale), fill=70)

    # Palm rest: the bottom of the panel, where wrists rest when riding the EQ and de-esser.
    for i in range(40):
        y = H - i * 2 * scale
        dr.line((0, y, W, y), fill=int(max(0, 110 - i * 3)), width=2 * scale)
    for _ in range(25):
        x, y = rng.uniform(0, W), rng.uniform(H * 0.8, H)
        rr = rng.uniform(20, 60) * scale
        dr.ellipse((x - rr, y - rr * 0.6, x + rr, y + rr * 0.6), fill=rng.randint(40, 100))

    # Grime: along the edges of the module plates, in their corners, around screws and bezels.
    for s in L["sections"]:
        x0, y0, x1, y1 = (v * scale for v in rect(s["rect"]))
        dg.rectangle((x0 - 2 * scale, y0 - 2 * scale, x1 + 2 * scale, y1 + 2 * scale), outline=200, width=3 * scale)
        for (cx, cy) in ((x0, y0), (x1, y0), (x0, y1), (x1, y1)):
            dg.ellipse((cx - 16 * scale, cy - 16 * scale, cx + 16 * scale, cy + 16 * scale), fill=120)
    for m in L["needleMeters"] + L["ledMeters"]:
        x0, y0, x1, y1 = (v * scale for v in rect(m))
        dg.rectangle((x0 - 9 * scale, y0 - 9 * scale, x1 + 9 * scale, y1 + 9 * scale), outline=150, width=3 * scale)
    for (cx, cy) in screw_positions():
        dg.ellipse(((cx - 9) * scale, (cy - 9) * scale, (cx + 9) * scale, (cy + 9) * scale), outline=170, width=3 * scale)
    for (cx, cy) in ((0, 0), (BASE_W, 0), (0, BASE_H), (BASE_W, BASE_H)):
        dg.ellipse(((cx - 70) * scale, (cy - 70) * scale, (cx + 70) * scale, (cy + 70) * scale), fill=60)

    # Mottle everything a little, so nothing looks drawn with a ruler.
    mottle = Image.effect_noise((W // 16, H // 16), 60).resize((W, H), Image.BICUBIC)
    rub = ImageChops.multiply(rub.filter(ImageFilter.GaussianBlur(7 * scale)), mottle.point(lambda v: min(255, v + 90)))
    grime = ImageChops.multiply(grime.filter(ImageFilter.GaussianBlur(5 * scale)), mottle.point(lambda v: min(255, v + 60)))
    scratch = scratch.filter(ImageFilter.GaussianBlur(0.45 * scale / 2))

    wear = Image.merge("RGB", (scratch, rub, grime))
    wear_path = os.path.join(TMP, "wear.png")
    wear.save(wear_path)

    # Paint wear: rubbed areas lose paint, scratches cut through it, a few chips everywhere.
    paint = Image.new("L", (W, H), 255)
    paint = ImageChops.subtract(paint, rub.point(lambda v: int(v * 0.9)))
    paint = ImageChops.subtract(paint, scratch.point(lambda v: v))
    dp = ImageDraw.Draw(paint)
    for _ in range(2600):
        x, y = rng.uniform(0, W), rng.uniform(0, H)
        rr = rng.uniform(0.4, 1.6) * scale
        dp.ellipse((x - rr, y - rr, x + rr, y + rr), fill=rng.randint(0, 120))
    fine = Image.effect_noise((W // 2, H // 2), 40).resize((W, H), Image.BICUBIC)
    paint = ImageChops.multiply(paint, fine.point(lambda v: min(255, 150 + v)))
    paint = paint.resize((BASE_W, BASE_H), Image.LANCZOS).point(lambda v: max(60, v))
    paint.save(os.path.join(OUT_DIR, "paint_wear.png"), optimize=True)
    return wear_path


def screw_positions():
    """Panel corner screws and the small screws holding each module plate."""
    pos = [(10, 10), (BASE_W - 10, 10), (10, BASE_H - 10), (BASE_W - 10, BASE_H - 10)]
    return pos


def plate_screw_positions(s):
    x0, y0, x1, y1 = rect(s["rect"])
    inset = 7
    return [(x0 + inset, y1 - inset), (x1 - inset, y1 - inset)]


def to_world(x, y):
    return x * PX, -y * PX


# ---------------------------------------------------------------- panel


def render_panel(samples):
    wear_path = make_wear_maps()
    scale = 1  # supersampling factor over the 2x output
    W, H = BASE_W * 2, BASE_H * 2
    scene = reset_scene(W * scale, H * scale, samples, transparent=False)
    wear = bpy.data.images.load(wear_path)
    wear.colorspace_settings.name = "Non-Color"

    mat_panel = brushed_metal("panel", NAVY, roughness=0.36, streak_scale=(0.6, 140.0, 1.0), wear_image=wear)
    mat_plate = brushed_metal("plate", NAVY_DEEP, roughness=0.42, streak_scale=(0.6, 160.0, 1.0), wear_image=wear)
    mat_paint = satin("paint", PAINT, roughness=0.6)
    mat_paint_ice = satin("paint_ice", ICE, roughness=0.5)
    mat_gunmetal = satin("gunmetal", GUNMETAL, roughness=0.32, metallic=0.85, wear_image=wear)
    mat_window = satin("window", (0.004, 0.004, 0.005, 1), roughness=0.6)
    mat_steel = brushed_metal("steel", (0.55, 0.57, 0.6, 1), roughness=0.3, spun=True)
    mat_slot = satin("slot", (0.01, 0.01, 0.012, 1), roughness=0.6)

    w, h = BASE_W * PX, BASE_H * PX
    box("panel", (w, h, 0.2), (w / 2, -h / 2, -0.1), mat_panel, bevel=0.02)

    plate_top = 0.018
    for s in L["sections"]:
        x0, y0, x1, y1 = rect(s["rect"])
        (wx0, wy0), (wx1, wy1) = to_world(x0, y0), to_world(x1, y1)
        box("plate_" + s["title"], (wx1 - wx0, wy0 - wy1, 0.036), ((wx0 + wx1) / 2, (wy0 + wy1) / 2, 0.0), mat_plate, bevel=0.012)
        for i, (sx, sy) in enumerate(plate_screw_positions(s)):
            screw(to_world(sx, sy), 0.045, mat_steel, mat_slot, 20 + 47 * i + len(s["title"]) * 13, z=plate_top, burred=(i + len(s["title"])) % 4 == 0)

    # Meter bezels: a gunmetal frame around a dark window the meter draws into.
    for m in L["needleMeters"]:
        x0, y0, x1, y1 = rect(m)
        (ox0, oy0), (ox1, oy1) = to_world(x0 - 7, y0 - 7), to_world(x1 + 7, y1 + 7)
        (ix0, iy0), (ix1, iy1) = to_world(x0, y0), to_world(x1, y1)
        frame_box("bezel", (ox0, oy1, ox1, oy0), (ix0, iy1, ix1, iy0), plate_top, plate_top + 0.06, mat_gunmetal, bevel=0.012)
        box("window", (ix1 - ix0, iy0 - iy1, 0.01), ((ix0 + ix1) / 2, (iy0 + iy1) / 2, plate_top), mat_window)
        for sx in (x0 - 3.5, x1 + 3.5):
            screw(to_world(sx, (y0 + y1) / 2), 0.022, mat_steel, mat_slot, 70 + sx % 50, z=plate_top + 0.06)

    # LED slots.
    for m in L["ledMeters"]:
        x0, y0, x1, y1 = rect(m)
        (ox0, oy0), (ox1, oy1) = to_world(x0 - 4, y0 - 4), to_world(x1 + 4, y1 + 4)
        (ix0, iy0), (ix1, iy1) = to_world(x0, y0), to_world(x1, y1)
        frame_box("led_frame", (ox0, oy1, ox1, oy0), (ix0, iy1, ix1, iy0), plate_top, plate_top + 0.025, mat_gunmetal, bevel=0.006)
        box("led_window", (ix1 - ix0, iy0 - iy1, 0.01), ((ix0 + ix1) / 2, (iy0 + iy1) / 2, plate_top), mat_window)

    # Fader slot with its escutcheon plate.
    if "fader" in L:
        fd = L["fader"]
        fx, fy, fw, fh = fd["rect"]
        cx = fx + fw / 2
        top, bottom = fd["top"] - 14, fd["bottom"] + 14
        (ex0, ey0), (ex1, ey1) = to_world(cx - 13, top - 6), to_world(cx + 13, bottom + 6)
        (sx0, sy0), (sx1, sy1) = to_world(cx - 3, top), to_world(cx + 3, bottom)
        frame_box("escutcheon", (ex0, ey1, ex1, ey0), (sx0, sy1, sx1, sy0), plate_top, plate_top + 0.02, mat_gunmetal, bevel=0.006)
        box("slot", (sx1 - sx0, sy0 - sy1, 0.01), ((sx0 + sx1) / 2, (sy0 + sy1) / 2, plate_top), mat_window)
        for yy in (top - 1, bottom + 1):
            screw(to_world(cx, yy), 0.028, mat_steel, mat_slot, 35 + yy % 60, z=plate_top + 0.02)

    # Header: maker's mark, model, and the line on the right.
    if THEME and THEME.get("brand") == "flow":
        # The Flow maker's mark on every plugin of the family, then the product name in the
        # plugin's accent and the product's own mark ("logo").
        text("FLOW", (*to_world(24, 33), 0.001), 0.36, mat_paint, align="LEFT")
        wave_logo(to_world(128, 28), 0.95, 0.045, mat_paint_ice)
        title = text(THEME["title"], (*to_world(240, 33), 0.001), 0.15, mat_paint_ice, align="LEFT")
        bpy.context.view_layer.update()
        title_end = 240 + title.dimensions.x / PX
        if THEME.get("logo") == "reels":
            reels_logo(to_world(title_end + 30, 31), 0.07, mat_paint_ice)
        elif THEME.get("logo") == "needle":
            needle_logo(to_world(title_end + 26, 35), 0.12, mat_paint_ice)
        elif THEME.get("logo") == "plate":
            plate_logo(to_world(title_end + 32, 33), 0.13, mat_paint_ice)
        elif THEME.get("logo") == "ceiling":
            ceiling_logo(to_world(title_end + 34, 33), 0.15, mat_paint_ice)
        elif THEME.get("logo") == "reel":
            reel_logo(to_world(title_end + 30, 31), 0.11, mat_paint_ice)
        elif THEME.get("logo") == "twin":
            twin_logo(to_world(title_end + 34, 31), 0.10, mat_paint_ice)
        elif THEME.get("logo") == "volt":
            volt_logo(to_world(title_end + 42, 31), 0.20, mat_paint_ice)
        text(THEME["tagline"], (*to_world(BASE_W - 26, 33), 0.001), 0.105, mat_paint, align="RIGHT")
    elif THEME:
        title = text(THEME["title"], (*to_world(24, 33), 0.001), 0.36, mat_paint, align="LEFT")
        bpy.context.view_layer.update()
        title_end = 24 + title.dimensions.x / PX
        if THEME.get("logo") == "needle":
            needle_logo(to_world(title_end + 34, 33), 0.17, mat_paint_ice)
        elif THEME.get("logo") == "reels":
            reels_logo(to_world(title_end + 34, 30), 0.105, mat_paint_ice)
        if THEME.get("model"):
            text(THEME["model"], (*to_world(title_end + 64, 33), 0.001), 0.15, mat_paint_ice, align="LEFT")
        text(THEME["tagline"], (*to_world(BASE_W - 26, 33), 0.001), 0.105, mat_paint, align="RIGHT")
    else:
        text("FLOW", (*to_world(24, 33), 0.001), 0.36, mat_paint, align="LEFT")
        wave_logo(to_world(128, 28), 0.95, 0.045, mat_paint_ice)
        text("VOCAL STRIP", (*to_world(240, 33), 0.001), 0.15, mat_paint_ice, align="LEFT")
        text("CONSOLE VOCAL CHANNEL   |   4x OVERSAMPLED", (*to_world(BASE_W - 26, 33), 0.001), 0.105, mat_paint, align="RIGHT")

    for i, p in enumerate(screw_positions()):
        screw(to_world(*p), 0.075, mat_steel, mat_slot, (35, 112, 168, 61)[i], burred=i == 2)

    lights((w / 2, -h / 2), w / 16.4)
    camera((w / 2, -h / 2), w)

    out = os.path.join(TMP, "panel.png")
    render(out)
    img = Image.open(out).convert("RGB")
    if scale != 1:
        img = img.resize((W, H), Image.LANCZOS)
    img.save(os.path.join(OUT_DIR, "panel.jpg"), quality=90, optimize=True, progressive=False)


def needle_logo(centre, radius, mat):
    """A meter arc with a needle: the mark of the bus compressor."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    pivot = (cx, cy - radius * 0.55)
    arc = [(pivot[0] + radius * math.cos(math.radians(a)), pivot[1] + radius * math.sin(math.radians(a))) for a in range(35, 146, 3)]
    stroke(arc, 0.011)
    for a in (40, 65, 90, 115, 140):
        r0, r1 = radius * 0.82, radius * 0.95
        stroke([(pivot[0] + r0 * math.cos(math.radians(a)), pivot[1] + r0 * math.sin(math.radians(a))),
                (pivot[0] + r1 * math.cos(math.radians(a)), pivot[1] + r1 * math.sin(math.radians(a)))], 0.006)
    a = math.radians(118)
    stroke([pivot, (pivot[0] + radius * 1.05 * math.cos(a), pivot[1] + radius * 1.05 * math.sin(a))], 0.008)


def reels_logo(centre, radius, mat):
    """Two tape reels and the tape running between them: the mark of the tape echo."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    gap = radius * 1.25
    for rx in (cx - gap, cx + gap):
        ring = [(rx + radius * math.cos(math.radians(a)), cy + radius * math.sin(math.radians(a))) for a in range(0, 361, 6)]
        stroke(ring, 0.0085)
        for a in (90, 210, 330):  # hub spokes
            stroke([(rx + radius * 0.22 * math.cos(math.radians(a)), cy + radius * 0.22 * math.sin(math.radians(a))),
                    (rx + radius * 0.72 * math.cos(math.radians(a)), cy + radius * 0.72 * math.sin(math.radians(a)))], 0.006)
    # The tape: off the bottom of both reels, down to the heads between them.
    head_y = cy - radius * 1.55
    stroke([(cx - gap, cy - radius), (cx - gap * 0.35, head_y), (cx + gap * 0.35, head_y), (cx + gap, cy - radius)], 0.006)


def plate_logo(centre, half_width, mat):
    """A reverb plate hung in its frame by four springs: the mark of the plate reverb."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    fw, fh = half_width, half_width * 0.72          # frame
    pw, ph = half_width * 0.58, half_width * 0.36   # plate
    def box_outline(w, h):
        return [(cx - w, cy - h), (cx + w, cy - h), (cx + w, cy + h), (cx - w, cy + h), (cx - w, cy - h)]
    stroke(box_outline(fw, fh), 0.0075)
    stroke(box_outline(pw, ph), 0.0095)
    # A spring from each corner of the plate to the frame: a small zigzag.
    for sx in (-1, 1):
        for sy in (-1, 1):
            a = (cx + sx * pw, cy + sy * ph)
            b = (cx + sx * fw, cy + sy * fh)
            pts = [a]
            n = 7
            for i in range(1, n):
                t = i / n
                x = a[0] + (b[0] - a[0]) * t
                y = a[1] + (b[1] - a[1]) * t
                # perpendicular offset
                dx, dy = b[0] - a[0], b[1] - a[1]
                length = math.hypot(dx, dy)
                off = (0.016 if i % 2 else -0.016)
                pts.append((x - dy / length * off, y + dx / length * off))
            pts.append(b)
            stroke(pts, 0.004)
    # The driver in the middle of the plate.
    ring = [(cx + 0.03 * math.cos(math.radians(a)), cy + 0.03 * math.sin(math.radians(a))) for a in range(0, 361, 20)]
    stroke(ring, 0.006)


def ceiling_logo(centre, half_width, mat):
    """A waveform swelling up against a ceiling line, its peaks rounded off: the mark of
    the mastering strip (true-peak limiter)."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    top = half_width * 0.46
    # The ceiling, and two short ticks at its ends like a scale mark.
    stroke([(cx - half_width, cy + top), (cx + half_width, cy + top)], 0.0085)
    for sx in (-1, 1):
        stroke([(cx + sx * half_width, cy + top), (cx + sx * half_width, cy + top - 0.022)], 0.006)
    # The waveform: it grows from left to right and is held below the ceiling.
    limit = top - 0.024
    pts = []
    n = 140
    for i in range(n):
        t = i / (n - 1)
        x = cx - half_width * 0.92 + t * half_width * 1.84
        raw = (0.25 + 1.6 * t) * limit * math.sin(t * 5.5 * 2 * math.pi)
        y = limit * math.tanh(raw / limit)
        pts.append((x, cy - 0.006 + y))
    stroke(pts, 0.0065)


def reel_logo(centre, radius, mat):
    """One open tape reel, its tape running off over a playback head: the mark of the
    tape machine (ReelDrive)."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    def circle(r, x=cx, y=cy, a0=0, a1=361, step=6):
        return [(x + r * math.cos(math.radians(a)), y + r * math.sin(math.radians(a))) for a in range(a0, a1, step)]
    stroke(circle(radius), 0.0085)              # flange
    stroke(circle(radius * 0.62), 0.005)        # the wound tape pack
    stroke(circle(radius * 0.16), 0.006)        # hub
    for a in (90, 210, 330):                    # three windows in the flange, as spokes
        stroke([(cx + radius * 0.24 * math.cos(math.radians(a)), cy + radius * 0.24 * math.sin(math.radians(a))),
                (cx + radius * 0.56 * math.cos(math.radians(a)), cy + radius * 0.56 * math.sin(math.radians(a)))], 0.006)
    # Tape leaves the pack at the bottom and runs right, over a rounded head.
    head_x, head_y = cx + radius * 2.1, cy - radius * 0.62
    stroke([(cx, cy - radius * 0.62), (head_x, head_y + 0.006), (head_x + radius * 0.55, head_y + radius * 0.22)], 0.0055)
    stroke(circle(radius * 0.25, head_x, head_y - radius * 0.25, 0, 181, 10), 0.0075)
    stroke([(head_x - radius * 0.25, head_y - radius * 0.25), (head_x + radius * 0.25, head_y - radius * 0.25)], 0.0075)


def twin_logo(centre, radius, mat):
    """Two overlapping rings, the second one a little offset and thinner, with the short
    sine of a voice running through both: the mark of the vocal doubler (TwinTrack)."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    def circle(r, x, y, step=6):
        return [(x + r * math.cos(math.radians(a)), y + r * math.sin(math.radians(a))) for a in range(0, 361, step)]
    offset = radius * 0.62
    stroke(circle(radius, cx - offset / 2, cy), 0.0085)
    stroke(circle(radius, cx + offset / 2, cy), 0.0055)
    n = 40
    span = radius * 1.5
    stroke([(cx - span / 2 + span * i / (n - 1),
             cy + radius * 0.28 * math.sin(2 * math.pi * i / (n - 1))) for i in range(n)], 0.005)


def volt_logo(centre, height, mat):
    """Two teeth of a sawtooth whose last ramp breaks into a lightning bolt: the mark of the
    analog synth (SubVolt)."""
    cx, cy = centre
    def stroke(points, depth):
        curve = bpy.data.curves.new("mark", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = depth
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        spline.points.add(len(points) - 1)
        for i, (px_, py_) in enumerate(points):
            spline.points[i].co = (px_, py_, 0.002, 1)
        obj = bpy.data.objects.new("mark", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)
    h = height
    x0 = cx - h * 1.5
    # Saw: ramp up, drop, ramp up, drop.
    stroke([(x0, cy - h / 2), (x0 + h * 0.8, cy + h / 2), (x0 + h * 0.8, cy - h / 2),
            (x0 + h * 1.6, cy + h / 2), (x0 + h * 1.6, cy - h / 2)], 0.0075)
    # The bolt: down from the top right in a zigzag.
    bx = x0 + h * 2.15
    stroke([(bx + h * 0.32, cy + h * 0.62), (bx - h * 0.08, cy + h * 0.02), (bx + h * 0.22, cy + h * 0.02),
            (bx - h * 0.2, cy - h * 0.62)], 0.0085)


def wave_logo(origin, width, amplitude, mat, strands=3):
    """The Flow mark: three flowing sine strands, painted."""
    ox, oy = origin
    for s in range(strands):
        curve = bpy.data.curves.new("wave", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = 0.013 - 0.0025 * s
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        n = 80
        spline.points.add(n - 1)
        for i in range(n):
            t = i / (n - 1)
            px = ox + t * width
            py = oy - s * 0.065 + amplitude * math.sin(t * 2.2 * math.pi + s * 0.55) * (0.6 + 0.4 * t)
            spline.points[i].co = (px, py, 0.002, 1)
        obj = bpy.data.objects.new("wave", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(mat)
        bpy.context.collection.objects.link(obj)


# ---------------------------------------------------------------- knobs

KNOB_STYLES = {
    # name: (skirt, cap, pointer)
    "alu_blue": ("blue", "alu", "dark"),
    "alu_dark": ("dark", "alu", "dark"),
    "ice_dark": ("dark", "ice", "white"),
    "black_dark": ("dark", "black", "white"),
    "red_dark": ("dark", "red", "white"),
    "green_dark": ("dark", "green", "white"),
    "copper_dark": ("dark", "copper", "white"),
    "gold_dark": ("dark", "gold", "dark"),
}

if THEME:
    for name, st in THEME.get("knobStyles", {}).items():
        KNOB_STYLES[name] = (tuple(st["skirt"]) + (1,), st["cap"], st["pointer"])

CAP_COLOURS = {
    "alu": (0.80, 0.82, 0.85, 1),
    "ice": (0.04, 0.14, 0.42, 1),
    "black": (0.03, 0.032, 0.036, 1),
    "red": (0.42, 0.03, 0.025, 1),
    "green": (0.03, 0.22, 0.07, 1),
    "copper": (0.45, 0.17, 0.07, 1),
    "gold": (0.62, 0.42, 0.09, 1),
}

KNOB_FRAME_PX = 192  # final frame size; rendered at 2x and reduced


def render_knob(style, samples):
    skirt_kind, cap_kind, pointer_kind = KNOB_STYLES[style]
    frames = int(L["knobFrames"])
    ratio = float(L["knobFrameRatio"])
    R = 0.35  # a preamp-sized knob, so lights and materials behave as on the panel
    size = KNOB_FRAME_PX * 2
    scene = reset_scene(size, size, samples, transparent=True)

    skirt_colour = skirt_kind if isinstance(skirt_kind, tuple) else FLOW_BLUE if skirt_kind == "blue" else (0.02, 0.025, 0.035, 1)
    skirt = brushed_metal("skirt", skirt_colour, roughness=0.28, spun=True, edge_wear=0.35)
    body = satin("body", (0.012, 0.013, 0.016, 1), roughness=0.42, coat=0.3)
    cap = brushed_metal("cap", CAP_COLOURS[cap_kind], roughness=0.22 if cap_kind == "alu" else 0.26, spun=True)
    pointer = satin("pointer", (0.01, 0.01, 0.012, 1) if pointer_kind == "dark" else (0.92, 0.93, 0.95, 1), roughness=0.5)
    mark = satin("mark", PAINT, roughness=0.6)

    pivot = bpy.data.objects.new("pivot", None)
    bpy.context.collection.objects.link(pivot)
    skirt_h, body_h, cap_h = 0.16 * R, 0.55 * R, 0.035 * R
    parts = [
        cylinder("skirt", R, skirt_h, (0, 0, skirt_h / 2), skirt, bevel=0.03 * R),
        cylinder("body", R * 0.8, body_h, (0, 0, skirt_h + body_h / 2), body, bevel=0.035 * R, knurl=0.035),
        cylinder("cap", R * 0.64, cap_h, (0, 0, skirt_h + body_h + cap_h / 2 - 0.01 * R), cap, bevel=0.012 * R),
        box("pointer", (0.06 * R, 0.42 * R, 0.012 * R), (0, 0.38 * R, skirt_h + body_h + cap_h), pointer),
        box("skirt_mark", (0.05 * R, 0.16 * R, 0.01 * R), (0, 0.9 * R, skirt_h + 0.002), mark),
    ]
    for part in parts:
        part.parent = pivot

    shadow_catcher(R * 8)
    lights((0, 0), R / 1.05)  # the sample's DRIVE knob had radius 1.05
    camera((0, 0), 2 * R * ratio)

    # Keyframe a linear sweep -135..+135 degrees (0 = 12 o'clock, clockwise) and render the frames.
    scene.frame_start, scene.frame_end = 0, frames - 1
    for i in (0, frames - 1):
        angle = -135 + 270 * i / (frames - 1)
        pivot.rotation_euler = (0, 0, -math.radians(angle))
        pivot.keyframe_insert("rotation_euler", index=2, frame=i)
    for fc in pivot.animation_data.action.fcurves:
        for kp in fc.keyframe_points:
            kp.interpolation = "LINEAR"

    frame_dir = os.path.join(TMP, "knob_" + style)
    os.makedirs(frame_dir, exist_ok=True)
    scene.render.filepath = os.path.join(frame_dir, "f")
    bpy.ops.render.render(animation=True)

    strip = Image.new("RGBA", (KNOB_FRAME_PX, KNOB_FRAME_PX * frames))
    for i in range(frames):
        src = os.path.join(frame_dir, "f%04d.png" % i)
        frame = downsample(src, os.path.join(frame_dir, "small.png"), (KNOB_FRAME_PX, KNOB_FRAME_PX), fade_edges=True)
        strip.paste(frame, (0, i * KNOB_FRAME_PX))
    save_strip(strip, os.path.join(OUT_DIR, "knob_" + style))


def save_strip(strip, stem):
    """A filmstrip as PNG would be ~6 MB (brushed metal does not compress). Store colour as JPEG
    and a single alpha frame as a grey PNG instead; the plugin joins them when loading."""
    rgba = strip.convert("RGBA")
    rgba.convert("RGB").save(stem + ".jpg", quality=92, optimize=True, subsampling=0)
    # Knob and shadow outline do not change as the knob turns (pointer and marks sit on top of the
    # opaque cap and skirt), so one alpha frame serves them all: the average of every frame,
    # which also averages away the path-tracing noise in the shadow.
    side = rgba.width
    frames = rgba.height // side
    acc = [0.0] * (side * side)
    full = rgba.getchannel("A")
    for i in range(frames):
        data = full.crop((0, i * side, side, (i + 1) * side)).getdata()
        acc = [a + v for a, v in zip(acc, data)]
    alpha = Image.new("L", (side, side))
    alpha.putdata([int(round(a / frames)) for a in acc])
    alpha = soften_shadow(alpha)
    alpha.save(stem + "_alpha.png", optimize=True)


def soften_shadow(alpha):
    """Halve the shadow outside the knob: at full strength it reads as a bigger, dark knob
    and swallows the painted scale."""
    side = alpha.width
    knob_r = side / (2 * float(L["knobFrameRatio"]))
    disc = Image.new("L", (side, side), 0)
    ImageDraw.Draw(disc).ellipse((side / 2 - knob_r, side / 2 - knob_r, side / 2 + knob_r, side / 2 + knob_r), fill=255)
    disc = disc.filter(ImageFilter.GaussianBlur(1.0))
    return Image.composite(alpha, alpha.point(lambda v: int(v * 0.45)), disc)


if WHAT == "soften":
    # Apply soften_shadow to existing alpha frames.
    for name in sorted(os.listdir(OUT_DIR)):
        if name.startswith("knob_") and name.endswith("_alpha.png"):
            path = os.path.join(OUT_DIR, name)
            soften_shadow(Image.open(path).convert("L")).save(path, optimize=True)

if WHAT == "split":
    # Convert RGBA filmstrips from an older run: blender -b -P flow_assets.py -- layout out split
    for name in sorted(os.listdir(OUT_DIR)):
        if name.startswith("knob_") and name.endswith(".png") and not name.endswith("_alpha.png"):
            path = os.path.join(OUT_DIR, name)
            save_strip(Image.open(path), path[:-4])
            os.remove(path)


# ---------------------------------------------------------------- switches


def render_button(w, h, lit, samples):
    margin = float(L["buttonMargin"])
    size = (int((w + 2 * margin) * 4), int((h + 2 * margin) * 4))
    reset_scene(size[0], size[1], samples, transparent=True)

    mat_gunmetal = satin("gunmetal", GUNMETAL, roughness=0.32, metallic=0.85)
    mat_lens = lamp_material("lens", lit, ICE, themed=True) if THEME else lamp_material("lens", lit)
    bw, bh = w * PX, h * PX
    box("bezel", (bw, bh, 0.12), (0, 0, 0.06), mat_gunmetal, bevel=0.025)
    box("lens", (bw - 0.07, bh - 0.06, 0.04), (0, 0, 0.13), mat_lens, bevel=0.012)

    shadow_catcher(3.0)
    lights((0, 0), 0.25)
    camera((0, 0), (w + 2 * margin) * PX)

    src = os.path.join(TMP, "button.png")
    render(src)
    name = "button_%dx%d_%s.png" % (w, h, "on" if lit else "off")
    downsample(src, os.path.join(OUT_DIR, name), (size[0] // 2, size[1] // 2), fade_margin=margin * 2)


# ---------------------------------------------------------------- fader cap


def render_fader(samples):
    fd = L["fader"]
    cw, ch = fd["capSize"]
    margin = float(fd["capMargin"])
    size = (int((cw + 2 * margin) * 4), int((ch + 2 * margin) * 4))
    reset_scene(size[0], size[1], samples, transparent=True)

    mat_body = satin("cap_body", (0.03, 0.032, 0.038, 1), roughness=0.35, metallic=0.8, coat=0.2)
    mat_top = brushed_metal("cap_top", (0.12, 0.13, 0.15, 1), roughness=0.3, streak_scale=(90.0, 0.6, 1.0))
    mat_groove = satin("groove", (0.008, 0.008, 0.01, 1), roughness=0.5)
    mat_index = satin("index", (0.92, 0.93, 0.95, 1), roughness=0.4)

    w, h = cw * PX, ch * PX
    box("cap", (w, h, 0.22), (0, 0, 0.11), mat_body, bevel=0.04, segments=4)
    box("top", (w * 0.9, h * 0.9, 0.02), (0, 0, 0.225), mat_top, bevel=0.012)
    for t in (-0.36, -0.24, 0.24, 0.36):
        box("groove", (w * 0.8, 0.012, 0.012), (0, t * h, 0.236), mat_groove)
    box("index", (w * 0.86, 0.022, 0.006), (0, 0, 0.237), mat_index)

    shadow_catcher(3.0)
    lights((0, 0), 0.3)
    camera((0, 0), (ch + 2 * margin) * PX if ch > cw else (cw + 2 * margin) * PX)
    bpy.context.scene.camera.data.sensor_fit = "VERTICAL" if ch > cw else "HORIZONTAL"

    src = os.path.join(TMP, "fader.png")
    render(src)
    downsample(src, os.path.join(OUT_DIR, "fader_cap.png"), (size[0] // 2, size[1] // 2), fade_margin=margin * 2)


# ---------------------------------------------------------------- main

os.makedirs(OUT_DIR, exist_ok=True)
if WHAT in ("all", "panel"):
    render_panel(SAMPLES or 160)
if WHAT in ("all", "fader") and "fader" in L:
    render_fader(SAMPLES or 96)
if WHAT in ("all", "buttons"):
    sizes = sorted({(b["rect"][2], b["rect"][3]) for b in L["buttons"]})
    for (w, h) in sizes:
        for lit in (False, True):
            render_button(w, h, lit, SAMPLES or 96)
if WHAT == "all" or WHAT == "knobs" or WHAT.startswith("knob:"):
    styles = WHAT.split(":")[1].split(",") if WHAT.startswith("knob:") else \
        list(THEME.get("knobStyles", {})) if THEME else list(KNOB_STYLES)
    for style in styles:
        render_knob(style, SAMPLES or 24)
print("flow assets written to", OUT_DIR)
