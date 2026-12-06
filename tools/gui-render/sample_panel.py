"""Flow design language - sample panel.

Renders a piece of console front panel with Blender/Cycles to judge the look:
blue anodised brushed-aluminium panel, two knob styles, lit and unlit
buttons, silkscreen legends, the Flow wave logo, and a row of knobs at
different angles (the filmstrip principle used for the real plugin GUIs).

Run headless:
    blender -b -P tools/gui-render/sample_panel.py -- out.png [samples] [detail]
"""

import math
import sys

import bmesh
import bpy

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = argv[0] if argv else "sample-panel.png"
SAMPLES = int(argv[1]) if len(argv) > 1 else 96
FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf"

# ---------------------------------------------------------------- palette

NAVY = (0.018, 0.040, 0.095, 1)          # anodised panel
NAVY_DEEP = (0.010, 0.020, 0.048, 1)     # recessed section panel
FLOW_BLUE = (0.035, 0.22, 0.75, 1)       # anodised knob skirt
ICE = (0.30, 0.72, 1.00, 1)              # lamps, logo accent
PAINT = (0.80, 0.82, 0.85, 1)            # silkscreen
GUNMETAL = (0.045, 0.048, 0.055, 1)

# ---------------------------------------------------------------- scene

scene = bpy.context.scene
for obj in list(bpy.data.objects):
    bpy.data.objects.remove(obj, do_unlink=True)

scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = SAMPLES
scene.cycles.use_denoising = False  # the distro Blender build has no OpenImageDenoise; use more samples
scene.render.resolution_x = 1600
scene.render.resolution_y = 800
scene.render.film_transparent = False
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"


def node_material(name):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    bsdf = nodes["Principled BSDF"]
    return mat, nodes, mat.node_tree.links, bsdf


def brushed_metal(name, colour, roughness=0.32, streak_scale=(0.6, 90.0, 1.0), spun=False):
    """Metal with fine brushing: linear streaks, or concentric (spun) for knob caps."""
    mat, nodes, links, bsdf = node_material(name)
    bsdf.inputs["Base Color"].default_value = colour
    bsdf.inputs["Metallic"].default_value = 1.0
    bsdf.inputs["Roughness"].default_value = roughness

    coords = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 3.0
    noise.inputs["Detail"].default_value = 8.0
    ramp = nodes.new("ShaderNodeMapRange")
    ramp.inputs["To Min"].default_value = roughness * 0.75
    ramp.inputs["To Max"].default_value = roughness * 1.25
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.08
    bump.inputs["Distance"].default_value = 0.002

    if spun:
        # Concentric brushing: noise of the distance from the knob axis.
        sep = nodes.new("ShaderNodeSeparateXYZ")
        length = nodes.new("ShaderNodeVectorMath")
        length.operation = "LENGTH"
        comb = nodes.new("ShaderNodeCombineXYZ")
        mult = nodes.new("ShaderNodeMath")
        mult.operation = "MULTIPLY"
        mult.inputs[1].default_value = 140.0
        links.new(coords.outputs["Object"], sep.inputs[0])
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

    links.new(noise.outputs["Fac"], ramp.inputs["Value"])
    links.new(ramp.outputs[0], bsdf.inputs["Roughness"])
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs[0], bsdf.inputs["Normal"])
    return mat


def satin(name, colour, roughness=0.45, metallic=0.0, coat=0.0):
    mat, _, _, bsdf = node_material(name)
    bsdf.inputs["Base Color"].default_value = colour
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Coat Weight"].default_value = coat
    return mat


def lamp(name, lit):
    mat, _, _, bsdf = node_material(name)
    bsdf.inputs["Roughness"].default_value = 0.18
    bsdf.inputs["Coat Weight"].default_value = 1.0
    if lit:
        bsdf.inputs["Base Color"].default_value = (0.20, 0.55, 1.0, 1)
        bsdf.inputs["Emission Color"].default_value = (0.10, 0.45, 1.0, 1)
        bsdf.inputs["Emission Strength"].default_value = 2.2
    else:
        bsdf.inputs["Base Color"].default_value = (0.05, 0.08, 0.11, 1)
    return mat


MAT_PANEL = brushed_metal("panel", NAVY, roughness=0.36)
MAT_SECTION = satin("section", NAVY_DEEP, roughness=0.55, metallic=0.6)
MAT_SKIRT = brushed_metal("skirt_blue", FLOW_BLUE, roughness=0.28, spun=True)
MAT_SKIRT_DARK = brushed_metal("skirt_dark", (0.02, 0.025, 0.035, 1), roughness=0.3, spun=True)
MAT_BODY = satin("knob_body", (0.012, 0.013, 0.016, 1), roughness=0.42, coat=0.3)
MAT_CAP_ALU = brushed_metal("cap_alu", (0.80, 0.82, 0.85, 1), roughness=0.22, spun=True)
MAT_CAP_ICE = brushed_metal("cap_ice", (0.04, 0.14, 0.42, 1), roughness=0.24, spun=True)
MAT_POINTER_DARK = satin("pointer_dark", (0.01, 0.01, 0.012, 1), roughness=0.6)
MAT_POINTER_WHITE = satin("pointer_white", (0.92, 0.93, 0.95, 1), roughness=0.4)
MAT_PAINT = satin("paint", PAINT, roughness=0.6)
MAT_PAINT_ICE = satin("paint_ice", ICE, roughness=0.5)
MAT_GUNMETAL = satin("gunmetal", GUNMETAL, roughness=0.32, metallic=0.85)
MAT_STEEL = brushed_metal("steel", (0.55, 0.57, 0.6, 1), roughness=0.3, spun=True)
MAT_LAMP_ON = lamp("lamp_on", True)
MAT_LAMP_OFF = lamp("lamp_off", False)
MAT_LENS_TEXT_ON = satin("lens_text_on", (0.0, 0.01, 0.03, 1), roughness=0.7)
MAT_LENS_TEXT_OFF = satin("lens_text_off", (0.45, 0.5, 0.56, 1), roughness=0.5)

FONT = bpy.data.fonts.load(FONT_PATH)

# ---------------------------------------------------------------- helpers

SECTION_TOP = 0.016  # top surface of the recessed section plates; print above it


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
        obj.data.use_auto_smooth = True
        obj.data.auto_smooth_angle = math.radians(40)
    return obj


def box(name, size, loc, mat, bevel=0.0):
    bpy.ops.mesh.primitive_cube_add(location=loc)
    obj = bpy.context.object
    obj.name = name
    obj.scale = (size[0] / 2, size[1] / 2, size[2] / 2)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, mat, bevel)


def cylinder(name, radius, depth, loc, mat, bevel=0.0, segments=96, knurl=0):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=segments, radius1=radius, radius2=radius, depth=depth)
    if knurl:
        # Alternate the rim vertices in and out: vertical grip ridges.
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


def text(body, loc, size, mat, align="CENTER", rot=0.0):
    curve = bpy.data.curves.new(type="FONT", name="txt")
    curve.body = body
    curve.font = FONT
    curve.size = size
    curve.align_x = align
    curve.align_y = "CENTER"
    curve.extrude = 0.0008
    obj = bpy.data.objects.new("txt_" + body, curve)
    obj.location = loc
    obj.rotation_euler = (0, 0, rot)
    obj.data.materials.append(mat)
    bpy.context.collection.objects.link(obj)
    return obj


def knob(loc, radius, angle_deg, style="blue", scale_marks=True, legend=None):
    """Console knob: anodised skirt, knurled body, spun cap with pointer.
    angle_deg: pointer angle, 0 = 12 o'clock, positive = clockwise."""
    x, y = loc
    pivot = bpy.data.objects.new("knob_pivot", None)
    pivot.location = (x, y, SECTION_TOP)
    bpy.context.collection.objects.link(pivot)

    skirt_h, body_h, cap_h = 0.16 * radius, 0.55 * radius, 0.035 * radius
    skirt_mat = MAT_SKIRT if style == "blue" else MAT_SKIRT_DARK
    cap_mat = MAT_CAP_ALU if style == "blue" else MAT_CAP_ICE
    pointer_mat = MAT_POINTER_DARK if style == "blue" else MAT_POINTER_WHITE

    parts = [
        cylinder("skirt", radius, skirt_h, (0, 0, skirt_h / 2), skirt_mat, bevel=0.03 * radius),
        cylinder("body", radius * 0.8, body_h, (0, 0, skirt_h + body_h / 2), MAT_BODY, bevel=0.035 * radius, knurl=0.035),
        cylinder("cap", radius * 0.64, cap_h, (0, 0, skirt_h + body_h + cap_h / 2 - 0.01 * radius), cap_mat, bevel=0.012 * radius),
        box("pointer", (0.055 * radius, 0.42 * radius, 0.012 * radius), (0, 0.38 * radius, skirt_h + body_h + cap_h), pointer_mat),
        # Skirt index line, like an engraved mark filled with paint.
        box("skirt_mark", (0.05 * radius, 0.16 * radius, 0.01 * radius), (0, 0.9 * radius, skirt_h + 0.002), MAT_PAINT),
    ]
    for part in parts:
        part.parent = pivot
    pivot.rotation_euler = (0, 0, -math.radians(angle_deg))

    if scale_marks:
        for i in range(11):
            a = math.radians(-135 + 27 * i)
            major = i % 2 == 0
            r0, r1 = radius * 1.12, radius * (1.30 if major else 1.22)
            cx, cy = x + math.sin(a) * (r0 + r1) / 2, y + math.cos(a) * (r0 + r1) / 2
            mark = box("tick", (0.035 * radius if major else 0.025 * radius, r1 - r0, 0.002), (cx, cy, SECTION_TOP + 0.001), MAT_PAINT)
            mark.rotation_euler = (0, 0, -a)
            if major:
                tx, ty = x + math.sin(a) * radius * 1.5, y + math.cos(a) * radius * 1.5
                text(str(i), (tx, ty, SECTION_TOP + 0.001), 0.17 * radius, MAT_PAINT)

    if legend:
        text(legend, (x, y + radius * 1.82, SECTION_TOP + 0.001), 0.2, MAT_PAINT)


def button(loc, label, lit):
    x, y = loc
    z = SECTION_TOP
    box("bezel", (0.9, 0.58, 0.22), (x, y, z + 0.11), MAT_GUNMETAL, bevel=0.05)
    box("lens", (0.72, 0.40, 0.06), (x, y, z + 0.235), MAT_LAMP_ON if lit else MAT_LAMP_OFF, bevel=0.025)
    text(label, (x, y, z + 0.268), 0.2, MAT_LENS_TEXT_ON if lit else MAT_LENS_TEXT_OFF)


def screw(loc):
    x, y = loc
    cylinder("screw", 0.17, 0.06, (x, y, 0.03), MAT_STEEL, bevel=0.03, segments=48)
    slot = box("slot", (0.25, 0.04, 0.02), (x, y, 0.065), MAT_POINTER_DARK)
    slot.rotation_euler = (0, 0, math.radians(35))


def wave_logo(origin, width, amplitude, strands=3):
    """The Flow mark: three flowing sine strands, drawn as flat painted tubes."""
    ox, oy = origin
    for s in range(strands):
        curve = bpy.data.curves.new("wave", type="CURVE")
        curve.dimensions = "3D"
        curve.bevel_depth = 0.022 - 0.004 * s
        curve.bevel_resolution = 2
        spline = curve.splines.new("POLY")
        n = 80
        spline.points.add(n - 1)
        for i in range(n):
            t = i / (n - 1)
            px = ox + t * width
            py = oy - s * 0.11 + amplitude * math.sin(t * 2.2 * math.pi + s * 0.55) * (0.6 + 0.4 * t)
            spline.points[i].co = (px, py, 0.002, 1)
        obj = bpy.data.objects.new("wave", curve)
        obj.scale = (1, 1, 0.15)
        obj.data.materials.append(MAT_PAINT_ICE)
        bpy.context.collection.objects.link(obj)


# ---------------------------------------------------------------- panel

box("panel", (16.4, 8.4, 0.2), (0, 0, -0.1), MAT_PANEL, bevel=0.04)
# Recessed darker section, like a separate module plate.
box("section_left", (8.6, 5.8, 0.03), (-3.35, -0.55, 0.0), MAT_SECTION, bevel=0.03)
box("section_right", (5.6, 5.8, 0.03), (4.25, -0.55, 0.0), MAT_SECTION, bevel=0.03)

# Header: logo, model name, section titles.
text("FLOW", (-7.45, 3.32, 0.001), 0.62, MAT_PAINT, align="LEFT")
wave_logo((-5.75, 3.45), 1.5, 0.08)
text("VOCAL STRIP", (-4.0, 3.32, 0.001), 0.26, MAT_PAINT_ICE, align="LEFT")
text("DESIGN SAMPLE", (7.45, 3.32, 0.001), 0.2, MAT_PAINT, align="RIGHT")
text("PREAMP", (-7.4, 1.95, SECTION_TOP + 0.001), 0.22, MAT_PAINT, align="LEFT")
text("SWITCHES  /  FILMSTRIP", (1.7, 1.95, SECTION_TOP + 0.001), 0.22, MAT_PAINT, align="LEFT")
box("rule_left", (8.2, 0.018, 0.002), (-3.35, 1.72, SECTION_TOP + 0.001), MAT_PAINT_ICE)
box("rule_right", (5.2, 0.018, 0.002), (4.25, 1.72, SECTION_TOP + 0.001), MAT_PAINT_ICE)

# Two knob styles.
knob((-5.2, -0.75), 1.05, 60, style="blue", legend="DRIVE")
knob((-1.5, -0.75), 1.05, -40, style="dark", legend="GAIN")

# Buttons: lit and unlit.
button((2.6, 0.75), "IN", True)
button((3.75, 0.75), "POST", False)
button((4.9, 0.75), "LISTEN", True)
text("ILLUMINATED SWITCHES", (3.75, 1.3, SECTION_TOP + 0.001), 0.14, MAT_PAINT)

# Filmstrip principle: the same knob at five angles.
for i, ang in enumerate((-135, -70, 0, 70, 135)):
    knob((2.15 + i * 1.05, -1.75), 0.36, ang, style="blue", scale_marks=False)
text("ONE KNOB, FIVE FRAMES OF ITS FILMSTRIP", (4.25, -2.75, SECTION_TOP + 0.001), 0.14, MAT_PAINT)

for sx in (-7.75, 7.75):
    for sy in (-3.75, 3.75):
        screw((sx, sy))

# ---------------------------------------------------------------- light and camera

world = bpy.data.worlds.new("world")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.20, 0.22, 0.26, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.35


def area_light(name, loc, rot, size, energy, colour=(1, 1, 1)):
    data = bpy.data.lights.new(name, "AREA")
    data.size = size
    data.energy = energy
    data.color = colour
    obj = bpy.data.objects.new(name, data)
    obj.location = loc
    obj.rotation_euler = rot
    bpy.context.collection.objects.link(obj)


# Big soft box above (what the metal reflects), key from top-left, cool rim from the right.
area_light("softbox", (0, 0, 14), (0, 0, 0), 22, 1600)
area_light("key", (-9, 7, 9), (math.radians(-38), math.radians(-40), 0), 6, 2200, (1.0, 0.97, 0.92))
area_light("rim", (10, -4, 5), (math.radians(50), math.radians(55), 0), 4, 700, (0.75, 0.85, 1.0))

cam_data = bpy.data.cameras.new("cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = 16.0
cam = bpy.data.objects.new("cam", cam_data)
cam.location = (0, 0, 20)
bpy.context.collection.objects.link(cam)
scene.camera = cam

# Soft glow around the lit lamps.
scene.use_nodes = True
tree = scene.node_tree
render_layers = tree.nodes["Render Layers"]
composite = tree.nodes["Composite"]
glare = tree.nodes.new("CompositorNodeGlare")
glare.glare_type = "FOG_GLOW"
glare.quality = "HIGH"
glare.threshold = 0.9
glare.size = 7
glare.mix = -0.6
tree.links.new(render_layers.outputs["Image"], glare.inputs["Image"])
tree.links.new(glare.outputs["Image"], composite.inputs["Image"])

if len(argv) > 2 and argv[2] == "detail":
    # Close-up of the DRIVE knob and the switches at 2.5x, to judge the detail.
    scene.render.resolution_percentage = 250
    scene.render.use_border = True
    scene.render.use_crop_to_border = True
    scene.render.border_min_x, scene.render.border_max_x = 0.05, 0.47
    scene.render.border_min_y, scene.render.border_max_y = 0.22, 0.68

scene.render.filepath = OUT
bpy.ops.render.render(write_still=True)
print("rendered", OUT)
