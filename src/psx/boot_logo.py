"""Build the Ship3out icon as a flat-shaded TMD for the BIOS."""
import struct


def boot_logo():
    vertices = {}
    faces = bytearray()
    cyan = (57, 184, 200)
    white = (227, 229, 213)
    slate = (51, 76, 79)

    def polygon(color, *points):
        ids = [vertices.setdefault(point, len(vertices)) for point in points]
        for i in range(1, len(ids) - 1):
            # Lit, flat, untextured F3: one normal and three vertex indices.
            faces.extend(struct.pack('<8B4H', 4, 3, 0, 0x20, *color, 0x20, 0, ids[0], ids[i], ids[i+1]))

    def rect(color, x, y, w, h):
        polygon(color, (x, y), (x+w, y), (x+w, y+h), (x, y+h))

    # Convex pieces of src/icon/ship3out.svg, in its original coordinates.
    # Share complete edges: integer projection can open cracks at T-junctions.
    rect(cyan, 692, 404, 40, 40)
    rect(cyan, 732, 404, 78, 40)
    rect(cyan, 692, 444, 40, 47)
    rect(cyan, 692, 491, 40, 40)
    rect(cyan, 732, 491, 40, 40)
    rect(cyan, 692, 539, 40, 40)
    rect(cyan, 692, 579, 40, 40)
    rect(cyan, 732, 579, 78, 40)
    rect(slate, 818, 404, 44, 40)
    polygon(slate, (818, 579), (858, 579), (818, 619))
    polygon(white, (772, 452), (787, 452), (847, 512), (800, 512), (772, 484))
    polygon(white, (800, 512), (847, 512), (787, 572), (772, 572), (772, 540))
    for x, color in ((815, white), (840, cyan)):
        polygon(color, (x, 452), (x+25, 452), (x+85, 512), (x+60, 512))
        polygon(color, (x+60, 512), (x+85, 512), (x+25, 572), (x, 572))

    # Offsets are relative to the object table after the 12-byte file header.
    vertex_start = 28 + len(faces)
    normal_start = vertex_start + 8 * len(vertices)
    header = struct.pack('<10I', 0x41, 0, 1, vertex_start, len(vertices), normal_start, 1, 28, len(faces)//16, 7)
    # Counter the BIOS camera tilt and fit between its two fixed captions.
    points = bytearray()
    for x, y in vertices:
        x, y = x - 797, y - 496
        points.extend(struct.pack('<hhh2x', round(3.6*x - 0.06*y), round(3.4*y + 0.06*x), round(-1.2*y)))
    # Face the BIOS key light, not the camera (which gives just ambient light).
    model = header + faces + points + struct.pack('<hhh2x', -4016, 0, -803)
    if len(model) > 7 * 2048:
        raise ValueError('Boot model exceeds sectors 5–11')
    return model
