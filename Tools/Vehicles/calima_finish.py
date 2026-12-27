"""Palm Heat's own finishes. Colours are sRGB and roughness and metal coverage are linear.
The name plate is constructed from the seven tiny patterns below, not the donor plate.
"""
import numpy as np

# Body, leather, mechanical parts and wheels use the same material IDs as the donor.
# The LED entries contain linear light at the parking brightness.
FINISHES = {
    0:  ('394045', .65, .46),
    1:  ('8eadbb', .05, .13),  # uses the game's existing vehicle glass
    2:  ('1c1f23', .10, .56),
    3:  ('2f3033', .03, .48),
    4:  ('20202a', .02, .76),
    5:  ('a7aaaf', .76, .31),
    6:  ('b66134', .04, .44),
    7:  ('312928', .01, .51),
    8:  ('8fdbef', .09, .27),
    9:  ('ece6ce', .19, .37),
    10: ('303441', .62, .26),
    11: ('dc4e29', .58, .22),
    12: ('ff7d1d', .08, .24),
    13: ('dd1222', .10, .20),
    14: ('d3f3ff', .16, .20),
    15: ('cacfdc', .87, .09),
    16: ('da3721', .42, .34),
    17: ('e3e1da', .76, .36),
    18: ('292726', .04, .59),
    19: ('222225', .03, .69),
    20: ('dac8aa', .82, .21),
    21: ('464956', .75, .27),
    28: ('34282e', .04, .56),
}
TEXTURED = (3, 4, 6, 7, 8, 9, 17, 19)
LIGHTS = {8: (.07, .32, .42), 12: (.64, .126, .002), 13: (.64, .004, .002), 14: (.73, .91, 1.13)}


def rgb(key):
    return np.frombuffer(bytes.fromhex(FINISHES[key][0]), np.uint8)


def plate():
    p = np.full((128, 512, 3), [221, 208, 166], np.uint8)
    p[::2] += 2
    p[:11] = p[-11:] = [28, 41, 48]
    p[11:18] = [190, 56, 28]
    p[:, :9] = p[:, -9:] = [28, 41, 48]
    glyphs = {'P': [30,17,17,30,16,16,16], 'A': [14,17,17,31,17,17,17],
              'L': [16,16,16,16,16,16,31], 'M': [17,27,21,21,17,17,17],
              '1': [4,12,20,4,4,4,31], '3': [30,1,1,14,1,1,30]}
    for pos, key in zip((35, 110, 185, 260, 354, 425), 'PALM13'):
        for y, row in enumerate(glyphs[key]):
            for x in range(5):
                if row & (16 >> x):
                    p[25+12*y:37+12*y, pos+x*11:pos+x*11+11] = [24, 38, 52]
    p[61:73, 325:346] = [179, 49, 30]
    return p


def maps(car):
    # Each entry is (index, RGB bytes). No source trademark images are used.
    x = np.clip((np.linspace(0., 1., 128)-.016)/.968, 0, 1)
    shade = np.clip((.32+.68*x)**.52, 0., 1.)[None, :, None]
    ramp = np.tile(np.rint(shade*255), (16, 1, 3)).astype('u1')
    y = np.linspace(0., 1., 256)[:, None, None]
    dark, light = np.array([110, 19, 16]), np.array([244, 94, 41])
    body = (dark+(light-dark)*np.clip(y*1.19, 0, 1))*shade
    # Narrow return below the doors follows the same heights on the body and both doors.
    body[(y[:, 0, 0] > .177) & (y[:, 0, 0] < .192)] = [253, 184, 112]
    body[y[:, 0, 0] <= .168] *= [.32, .48, .66]
    yield 0, ramp
    yield 1, np.rint(body).astype('u1')
    yield 2, np.full((8, 8, 3), 255, dtype='u1')
    yield 3, car.texture(6)
    yield 4, plate()
    # Texture indices 9 and 10 in the GLB sample images 8 (base)
    # and 9 (tangent-space grooves) respectively.
    yield 5, car.texture(8)
    for slot, image in ((6, 4), (7, 5), (8, 12), (9, 9)):
        yield slot, car.texture(image)


def material(m):
    tint = [1., 1., 1.] if m in (9, 11) else list((rgb(m)/255.)**2.2)
    albedo = {11:1, 8:3, 9:4, 17:5}.get(m, 2 if m in TEXTURED or m in LIGHTS else 0)
    normal = {3:6, 4:6, 6:6, 7:7, 17:9, 19:8}.get(m, 255)
    return albedo, normal, (*tint, *FINISHES[m][1:], *LIGHTS.get(m, (0., 0., 0.)))


def coords(m, uv, shade, xyz):
    if m in TEXTURED:
        if m == 17:
            return uv*[20., 10.]
        if m == 19:
            return uv*[1., 4.] + [0., 1.5]
        if m in (3, 6):
            return uv*[200., 400.]
        if m == 7:
            return uv*[100., 100.]
        if m == 4:
            return uv*[2., 3.]
        if m == 9:
            return np.clip((uv-[.05, -.04])/[.9, 1.08], .01, .99)
        return uv
    return np.column_stack((.016+.968*shade, np.clip(xyz[:, 2]/138., .015, .985)))
