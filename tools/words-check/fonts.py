"""Which characters a TrueType font draws: its cmap table, read with the standard library."""
import pathlib, struct


def characters(path):
    data = pathlib.Path(path).read_bytes()
    tables = {}
    for k in range(struct.unpack(">H", data[4:6])[0]):
        tag, _, offset, _ = struct.unpack(">4sLLL", data[12 + 16 * k:28 + 16 * k])
        tables[tag] = offset
    cmap = tables[b"cmap"]
    out = set()
    for k in range(struct.unpack(">H", data[cmap + 2:cmap + 4])[0]):
        platform, encoding, offset = struct.unpack(">HHL", data[cmap + 4 + 8 * k:cmap + 12 + 8 * k])
        if (platform, encoding) not in ((0, 3), (0, 4), (0, 6), (3, 1), (3, 10)):
            continue
        at = cmap + offset
        kind = struct.unpack(">H", data[at:at + 2])[0]
        if kind == 4:
            out |= _format4(data, at)
        elif kind == 12:
            for g in range(struct.unpack(">L", data[at + 12:at + 16])[0]):
                first, last, glyph = struct.unpack(">LLL", data[at + 16 + 12 * g:at + 28 + 12 * g])
                out.update(range(first if glyph else first + 1, last + 1))
    return out


def _format4(data, at):
    count = struct.unpack(">H", data[at + 6:at + 8])[0] // 2

    def column(start, sign):
        return struct.unpack(f">{count}{sign}", data[start:start + 2 * count])
    ends = column(at + 14, "H")
    starts = column(at + 16 + 2 * count, "H")
    deltas = column(at + 16 + 4 * count, "h")
    ranges_at = at + 16 + 6 * count
    ranges = column(ranges_at, "H")
    out = set()
    for k in range(count):
        for c in range(starts[k], ends[k] + 1):
            if c == 0xFFFF:
                continue
            if ranges[k] == 0:
                glyph = (c + deltas[k]) & 0xFFFF
            else:
                where = ranges_at + 2 * k + ranges[k] + 2 * (c - starts[k])
                glyph = struct.unpack(">H", data[where:where + 2])[0]
                glyph = (glyph + deltas[k]) & 0xFFFF if glyph else 0
            if glyph:
                out.add(c)
    return out
