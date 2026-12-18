"""Numeric source guard: nonperiodic hex-untiled cloud support, filtered weather and sky history (evaluates the production expressions)."""
import math
import re
import struct
from pathlib import Path

NAME = 'cloud-field'
STAGE = 'source'
DESCRIPTION = 'hex-untiled world weather does not repeat at the EEP tile; far weather is filtered; sky history stays valid'
GUARDS = '#1283 repetition, small-tile clone grid, far-field weather alias streaks, #1105 sky false rejection'


def run(ctx, result):
    shader = Path(ctx.path('indra/vkclean/shaders/clean_vol_cloud_common.glsl')).read_text()
    temporal = Path(ctx.path('indra/vkclean/shaders/clean_vol_cloud_temporal.comp')).read_text()
    weather = Path(ctx.path('indra/vkclean/shaders/clean_vol_cloud_weather.comp')).read_text()
    noise = Path(ctx.path('indra/vkclean/shaders/clean_vol_cloud_field.glsl')).read_text()
    vc_h = Path(ctx.path('indra/newview/vkgfx/llcleanvolcloudsvk.h')).read_text()
    vc_cpp = Path(ctx.path('indra/newview/vkgfx/llcleanvolcloudsvk.cpp')).read_text()
    try:
        scope = {'clamp': lambda x, a, b: max(a, min(b, x)), 'max': max, 'min': min, 'log2': math.log2}

        # Confirm single world-space weather fetch and CPU/GPU weather size/mip parity.
        weather_fetches = re.findall(r'textureLod\s*\(\s*uVcWeather\b', shader)
        assert len(weather_fetches) == 1, ('expected 1 uVcWeather fetch per step', len(weather_fetches))
        wx_size = int(re.search(r'kWeatherSize\s*=\s*(\d+)', vc_cpp).group(1))
        wx_mips = int(re.search(r'kWeatherMipLevels\s*=\s*(\d+)', vc_h).group(1))
        assert wx_size == 1024 and wx_mips == 11 and wx_size == (1 << (wx_mips - 1))
        half_shift = float(re.search(r'halfTexel\s*=\s*min\(exp2\(ceil\(worldLod\)\s*-\s*([0-9.]+)\)', shader).group(1))
        assert half_shift == float(wx_mips), ('halfTexel shift mismatch', half_shift, wx_mips)

        # Actual weather producer hash constants and shifts; CPU uint arithmetic wraps like GLSL.
        body = noise[noise.index('uint wxHash('):noise.index('float wxValue(')]
        constants = [int(x) for x in re.findall(r'(\d+)u', body)]
        assert len(constants) == 7
        a, b, s0, c, s1, d, s2 = constants

        def hash2(x, y):
            h = ((x & 0xffffffff) * a + (y & 0xffffffff) * b) & 0xffffffff
            h = ((h ^ (h >> s0)) * c) & 0xffffffff
            h = ((h ^ (h >> s1)) * d) & 0xffffffff
            return (h ^ (h >> s2)) & 0xffffffff

        def value(x, y):
            ix, iy = math.floor(x), math.floor(y)
            u, v = x - ix, y - iy
            u = u * u * (3 - 2 * u)
            v = v * v * (3 - 2 * v)
            lo = hash2(ix, iy) * (1 - u) + hash2(ix + 1, iy) * u
            hi = hash2(ix, iy + 1) * (1 - u) + hash2(ix + 1, iy + 1) * u
            return (lo * (1 - v) + hi * v) / 4294967295

        # Parse production hex-untiling constants, matrices, salts, and coverage expressions.
        hex_scale = float(re.search(r'WX_HEX_SCALE\s*=\s*([0-9.]+)', weather).group(1))
        skew = [float(x) for x in re.search(
            r'WX_HEX_SKEW\s*=\s*mat2\(([^)]+)\)', weather).group(1).split(',')]
        unskew = [float(x) for x in re.search(
            r'WX_HEX_UNSKEW\s*=\s*mat2\(([^)]+)\)', weather).group(1).split(',')]
        assert len(skew) == 4 and len(unskew) == 4
        # GLSL mat2(c00, c10, c01, c11): col0 = (c00, c10), col1 = (c01, c11).
        tap_body = re.search(r'vec4 wxHexTap\([^)]*\)\s*\{(.*?)\n\}', weather, re.S).group(1)
        salts = [int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]+)u', tap_body)]
        assert len(salts) >= 6, ('wxHexTap salts missing', salts)
        sc_m = re.search(r'sc\s*=\s*mix\(\s*([0-9.]+)\s*,\s*([0-9.]+)\s*,', tap_body)
        sc_lo, sc_hi = float(sc_m.group(1)), float(sc_m.group(2))

        producer = re.search(r'float wxCoverage\([^)]*\)\s*\{(.*?)\n\}', weather, re.S).group(1)
        macro_expr = re.search(r'return\s+(.*?);', producer, re.S).group(1)
        macro_code = compile(macro_expr, 'wxCoverage return', 'eval')

        raw_expr = re.search(r'const float raw\s*=\s*(.*?);', weather).group(1)
        raw_expr = raw_expr.replace('n1.x', 'n1').replace('n2.x', 'n2').replace('pd2.z', 'pd2z')
        raw_code = compile(raw_expr, 'weather raw', 'eval')

        coverage_cutoff = float(re.search(r'if \(cov <= ([0-9.]+)\) return 0.0;', shader).group(1))

        def detail(u, v):
            return max(0.0, min(1.0, 0.5 + 0.24 * math.sin(math.tau * u)
                                + 0.20 * math.cos(math.tau * v)
                                + 0.15 * math.sin(math.tau * (3.0 * u + 2.0 * v))))

        def hex_tap(vx, vy, lx, ly, seed):
            h0 = hash2(vx ^ ((seed * salts[0]) & 0xffffffff), vy ^ ((seed * salts[1]) & 0xffffffff))
            h1 = hash2(vx ^ ((seed * salts[2] + salts[3]) & 0xffffffff),
                       vy ^ ((seed * salts[4] + salts[5]) & 0xffffffff))
            ox = (h0 & 0xffff) / 65536.0
            oy = (h0 >> 16) / 65536.0
            ang = (h1 & 0xffff) * (math.tau / 65536.0)
            sc = sc_lo + (sc_hi - sc_lo) * ((h1 >> 16) / 65536.0)
            cs, sn = math.cos(ang), math.sin(ang)
            sx, sy = lx * sc, ly * sc
            return detail(cs * sx - sn * sy + ox, sn * sx + cs * sy + oy)

        def hex_noise(stx, sty, seed):
            px, py = stx * hex_scale, sty * hex_scale
            gx = skew[0] * px + skew[2] * py
            gy = skew[1] * px + skew[3] * py
            cx, cy = math.floor(gx), math.floor(gy)
            fx, fy = gx - cx, gy - cy
            if fx + fy < 1.0:
                o1, o2, o3 = (0, 0), (1, 0), (0, 1)
                w1, w2, w3 = 1.0 - fx - fy, fx, fy
            else:
                o1, o2, o3 = (1, 1), (0, 1), (1, 0)
                w1, w2, w3 = fx + fy - 1.0, 1.0 - fx, 1.0 - fy
            inv_h = 1.0 / hex_scale

            def loc(ox, oy):
                dx, dy = fx - ox, fy - oy
                return (unskew[0] * dx + unskew[2] * dy) * inv_h, (unskew[1] * dx + unskew[3] * dy) * inv_h

            l1, l2, l3 = loc(*o1), loc(*o2), loc(*o3)
            s1 = hex_tap(cx + o1[0], cy + o1[1], l1[0], l1[1], seed)
            s2 = hex_tap(cx + o2[0], cy + o2[1], l2[0], l2[1], seed)
            s3 = hex_tap(cx + o3[0], cy + o3[1], l3[0], l3[1], seed)
            w1, w2, w3 = w1 * w1 * w1, w2 * w2 * w2, w3 * w3 * w3
            ws = w1 + w2 + w3
            w1 /= ws
            w2 /= ws
            w3 /= ws
            inv_n = 1.0 / math.sqrt(w1 * w1 + w2 * w2 + w3 * w3)
            return max(0.0, min(1.0, 0.5 + (w1 * (s1 - 0.5) + w2 * (s2 - 0.5) + w3 * (s3 - 0.5)) * inv_n))

        def macro_field(x, y):
            p, q = x / 12000.0, y / 12000.0
            wx = value(p * 0.7 + 17.3, q * 0.7 + 41.7) - 0.5
            wy = value(p * 0.7 - 63.1, q * 0.7 + 9.2) - 0.5
            p += wx * 0.75
            q += wy * 0.75
            fbm = (value(p, q) + 0.5 * value(p * 2.03 + 7.1, q * 2.03 + 7.1)
                   + 0.25 * value(p * 4.13 - 13.7, q * 4.13 - 13.7)) / 1.75
            return eval(macro_code, {'__builtins__': {}}, dict(scope, fbm=fbm))

        # Smooth continuous wind (no 8-bit quantum jump) and exact hex-boundary continuity.
        f32 = lambda x: struct.unpack('f', struct.pack('f', x))[0]
        wind_macro = [value(f32(21.3 + i * 0.1 / 12000.0), f32(24.7)) for i in range(128)]
        assert max(abs(b - a) for a, b in zip(wind_macro, wind_macro[1:])) < 1e-4
        wind_hex = [hex_noise(f32(127.4 + i * 0.1 / 2009.0), f32(83.2), 1) for i in range(128)]
        assert max(abs(b - a) for a, b in zip(wind_hex, wind_hex[1:])) < 5e-3
        assert abs(value(1 - 1e-6, 2.37) - value(1 + 1e-6, 2.37)) < 1e-8

        eps = 1e-6
        max_seam = 0.0
        inv_h = 1.0 / hex_scale
        for cx, cy in [(0, 0), (17, -23), (128, 95)]:
            for t in (0.17, 0.5, 0.83):
                for gx, gy, dgx, dgy in (
                    (cx + t, cy + (1.0 - t), eps, eps),  # f.x + f.y = 1
                    (cx, cy + t, eps, 0.0),              # f.x = 0
                    (cx + t, cy, 0.0, eps),              # f.y = 0
                ):
                    st1x = (unskew[0] * (gx - dgx) + unskew[2] * (gy - dgy)) * inv_h
                    st1y = (unskew[1] * (gx - dgx) + unskew[3] * (gy - dgy)) * inv_h
                    st2x = (unskew[0] * (gx + dgx) + unskew[2] * (gy + dgy)) * inv_h
                    st2y = (unskew[1] * (gx + dgx) + unskew[3] * (gy + dgy)) * inv_h
                    max_seam = max(max_seam, abs(hex_noise(st2x, st2y, 1) - hex_noise(st1x, st1y, 1)))
        assert max_seam < 5e-5, ('hex triangle seam discontinuity', max_seam)

        # Evaluate production raw/cov pipeline across wide world grid for both small and normal tiles.
        def field(x, y, tile, untiled):
            stx, sty = x / tile, y / tile
            if untiled:
                n1 = hex_noise(stx, sty, 1)
                n1wx = n1 - 0.5
                n1wy = value(stx * 1.37 + 11.3, sty * 1.37 + 27.9) - 0.5
                n2 = hex_noise(stx * 2.37 + n1wx * 0.30, sty * 2.37 + n1wy * 0.30, 2)
                macro = macro_field(x, y)
            else:
                n1 = detail(stx, sty)
                n2 = detail(stx * 16.0, sty * 16.0)
                macro = 0.5
            raw = eval(raw_code, {'__builtins__': {}},
                       dict(scope, n1=n1, n2=n2, pd2z=0.5, macro=macro, cloud_density=0.2))
            cov = math.sqrt(max(0.0, min(1.0, raw * 3.0 * 0.5)))
            return cov if cov > coverage_cutoff else 0.0

        def corr(xs, ys):
            am = sum(xs) / len(xs)
            bm = sum(ys) / len(ys)
            aa = sum((x - am) ** 2 for x in xs)
            bb = sum((y - bm) ** 2 for y in ys)
            return sum((x - am) * (y - bm) for x, y in zip(xs, ys)) / math.sqrt(aa * bb)

        scores = []
        for tile in (2009.0, 8097.0):
            for dx, dy in ((tile, 0.0), (0.0, tile)):
                old0, old1, new0, new1 = [], [], [], []
                for j in range(36):
                    for i in range(36):
                        x = -40000.0 + i * 2300.0
                        y = -40000.0 + j * 2300.0
                        old0.append(field(x, y, tile, False))
                        old1.append(field(x + dx, y + dy, tile, False))
                        new0.append(field(x, y, tile, True))
                        new1.append(field(x + dx, y + dy, tile, True))
                old, new = corr(old0, old1), corr(new0, new1)
                assert old > 0.95, ('fixture must expose former periodic support', tile, old)
                assert abs(new) < 0.25, ('tile autocorrelation too high', tile, dx, dy, new)
                scores.append((int(tile), round(old, 3), round(new, 3)))

        # Execute the production LOD expression for distant coarse march steps at 1024^2.
        lod_body = re.search(r'float vcWeatherLod\([^)]*\)\s*\{(.*?)\}', shader, re.S).group(1)
        texels_expr = re.search(r'const float texels\s*=\s*(.*?);', lod_body).group(1)
        lod_return = re.search(r'return (.*?);', lod_body).group(1)
        texels_code = compile(texels_expr, 'vcWeatherLod texels', 'eval')
        lod_code = compile(lod_return, 'vcWeatherLod return', 'eval')

        def eval_lod(footprint, extent):
            t = eval(texels_code, {'__builtins__': {}}, dict(scope, footprint=footprint, invExtent=1.0 / extent))
            return eval(lod_code, {'__builtins__': {}}, dict(scope, texels=t))

        # World-window far step (1500m footprint over 88192m extent; Nyquist stripe 160m)
        # and fine 300m footprint (over 8097m span; 32m stripe).
        lod_world = eval_lod(1500.0, 88192.0)
        assert lod_world > 4.0, ('world far-weather LOD too low', lod_world)
        w_world = (2 ** lod_world) * 88192.0 / wx_size
        resp_world = abs(math.sin(math.pi * w_world / 160.0) / (math.pi * w_world / 160.0))
        assert resp_world < 0.05, ('unfiltered world far-weather alias', lod_world, resp_world)

        lod_tile = eval_lod(300.0, 8097.0)
        assert lod_tile > 4.0, ('300m far-weather LOD too low', lod_tile)
        w_tile = (2 ** lod_tile) * 8097.0 / wx_size
        resp_tile = abs(math.sin(math.pi * w_tile / 32.0) / (math.pi * w_tile / 32.0))
        assert resp_tile < 0.05, ('unfiltered 32m stripe alias', lod_tile, resp_tile)

        # The shader history predicate is small enough to evaluate each return directly.
        body = re.search(r'bool vcSceneHistoryValid\([^)]*\)\s*\{(.*?)\n\}', temporal, re.S).group(1)
        returns = re.findall(r'return (.*?);', body)
        assert len(returns) == 3
        final = returns[2]
        branches = re.findall(r'if\s*\((.*?)\)\s*return\s+(\w+);', body, re.S)

        def compatible(scene, previous, end):
            env = {'abs': abs, 'max': max, 'scene': scene, 'previousScene': previous, 'cloudEnd': end}
            for predicate, answer in branches:
                predicate = predicate.replace('||', ' or ').replace('&&', ' and ').replace('!', ' not ')
                if eval(predicate.strip(), {'__builtins__': {}}, env):
                    return answer == 'true'
            return eval(final, {'__builtins__': {}}, env)

        half = lambda x: struct.unpack('e', struct.pack('e', x))[0]
        assert compatible(65000, half(65000), 60000)   # all-sky, FP16 sentinel
        assert compatible(25000, 12000, 10000)         # both beyond cloud exit: no truncation
        assert not compatible(1000, 65000, 10000)      # real foreground disocclusion
        assert not compatible(65000, 1000, 10000)
        assert not compatible(65000, 0, 10000)         # old/uninitialized metadata
        result.summary = (
            f'hex-untiled corr {scores}; seam {max_seam:.2e}; '
            f'far-weather LOD {lod_world:.2f}/{lod_tile:.2f} gain {resp_world:.3f}/{resp_tile:.3f}; '
            f'sky history predicate'
        )
    except (AssertionError, AttributeError, IndexError) as error:
        result.fail(str(error) or 'cloud field source contract missing')
