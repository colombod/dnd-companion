"""Bake small, numbered polyhedral dice for the round tray's rolling animation."""
from itertools import combinations, product
from math import atan2, cos, pi, sin, sqrt

from PIL import Image, ImageDraw, ImageFont
from spin_art import cross, dot, unit

SIDE = 64
FRAMES = 16
TINTS = ((204, 115, 227), (105, 206, 170), (132, 180, 232), (223, 128, 122),
         (232, 177, 102), (172, 147, 225), (114, 200, 214))


def mesh(sides):
    signs = (-1, 1)
    phi = (1 + sqrt(5)) / 2
    if sides == 4:
        vertices = [v for v in product(signs, repeat=3) if v[0] * v[1] * v[2] == 1]
    elif sides == 6:
        vertices = list(product(signs, repeat=3))
    elif sides == 8:
        vertices = [(s, 0, 0) for s in signs] + [(0, s, 0) for s in signs] + [(0, 0, s) for s in signs]
    elif sides == 10:
        height = 1.14
        belt = height * (1 - cos(pi / 5)) / (1 + cos(pi / 5))
        vertices = [(cos(i * pi / 5), sin(i * pi / 5), (-1)**i * belt) for i in range(10)]
        vertices.extend([(0, 0, height), (0, 0, -height)])
    elif sides == 12:
        vertices = list(product(signs, repeat=3))
        for a, b in product(signs, repeat=2):
            vertices.extend([(0, a / phi, b * phi), (a / phi, b * phi, 0), (b * phi, 0, a / phi)])
    elif sides == 20:
        vertices = [p for a, b in product(signs, repeat=2)
                    for p in [(0, a, b * phi), (a, b * phi, 0), (b * phi, 0, a)]]
    else:
        raise ValueError(sides)
    radius = max(sqrt(dot(v, v)) for v in vertices)
    vertices = [tuple(x / radius for x in v) for v in vertices]
    faces = {}
    for a, b, c in combinations(vertices, 3):
        normal = cross(tuple(y-x for x,y in zip(a,b)), tuple(y-x for x,y in zip(a,c)))
        if dot(normal, normal) < 1e-8:
            continue
        normal = unit(normal)
        if dot(a, normal) < 0:
            normal = tuple(-x for x in normal)
        distances = [dot(v, normal) - dot(a, normal) for v in vertices]
        if max(distances) > 1e-6:
            continue
        face = tuple(i for i, d in enumerate(distances) if abs(d) < 1e-6)
        if face in faces:
            continue
        center = tuple(sum(vertices[i][j] for i in face) / len(face) for j in range(3))
        u = unit(tuple(x-y for x,y in zip(vertices[face[0]], center)))
        v = cross(normal, u)
        polygon = sorted(face, key=lambda i: atan2(dot(vertices[i], v), dot(vertices[i], u)))
        faces[face] = (polygon, normal)
    assert len(faces) == sides
    return vertices, list(faces.values())


def render_type(sides, tint):
    percentile = sides == 100
    vertices, faces = mesh(10 if percentile else sides)
    values = list(range(1, len(faces) + 1))
    if sides == 6:
        values = []
        opposite = ((1, 6), (2, 5), (3, 4))
        for _, normal in faces:
            axis = max(range(3), key=lambda k: abs(normal[k]))
            values.append(opposite[axis][int(normal[axis] < 0)])
    scale = 3
    size = SIDE * scale
    light = unit((-.38, .61, .70))
    colors = [(0, 0, 0)] + [tuple(round(c * (0.16 + 0.84 * i / 12)) for c in tint) for i in range(13)] + [(246, 235, 208), (255, 251, 237)]
    palette = Image.new('P', (1, 1))
    palette.putpalette(bytes(c for color in colors for c in color) * 16)
    font = ImageFont.load_default(size=(9 if percentile else 12) * scale)
    for frame in range(FRAMES):
        angle = 2 * pi * frame / FRAMES
        im = Image.new('RGB', (size, size))
        draw = ImageDraw.Draw(im)
        placements = [(0.5, 0.5, .46, 0)]
        if percentile:
            placements = [(0.31, .39, .29, 1.1), (.69, .64, .29, 0)]
        for die, (cx, cy, radius, phase) in enumerate(placements):
            yaw = angle + phase + .4
            pitch = .42 + .29 * sin(angle + phase)
            def rotate(point):
                x,y,z = point
                x,z = x*cos(yaw)+z*sin(yaw), z*cos(yaw)-x*sin(yaw)
                return x,y*cos(pitch)-z*sin(pitch),y*sin(pitch)+z*cos(pitch)
            def project(point):
                x,y,z = rotate(point)
                r = size*radius/(1-.11*z)
                return size*cx+x*r, size*cy-y*r
            for index, (polygon, normal) in enumerate(faces):
                normal = rotate(normal)
                if normal[2] <= .04:
                    continue
                pts = [project(vertices[i]) for i in polygon]
                shade = 3 + round(8 * max(0, dot(normal, light)))
                draw.polygon(pts, fill=colors[shade])
                draw.line(pts + [pts[0]], fill=colors[min(13,shade+3)], width=scale, joint='curve')
                if normal[2] < .55:
                    continue
                x, y = (sum(p[k] for p in pts)/len(pts) for k in range(2))
                value = str(values[index])
                if percentile:
                    value = f'{index}0' if die == 0 else str(index)
                elif sides == 10:
                    value = str(index)
                draw.text((x,y),value,anchor='mm',font=font,fill=colors[15 if shade<8 else 1])
        image = im.resize((SIDE,SIDE), Image.Resampling.LANCZOS).quantize(palette=palette,dither=Image.Dither.NONE)
        yield image, colors


def lvgl_pool_frames():
    types = []
    for sides, tint in zip((4,6,8,10,12,20,100), TINTS):
        frames = []
        for image, colors in render_type(sides,tint):
            data = image.tobytes()
            palette = [c for i,(r,g,b) in enumerate(colors) for c in (b,g,r,255 if i else 0)]
            packed = palette + [((a%16)<<4) | (b%16) for a,b in zip(data[::2],data[1::2])]
            frames.append('{'+','.join(map(str,packed))+'}')
        types.append('{'+',\n'.join(frames)+'}')
    return ',\n'.join(types)
