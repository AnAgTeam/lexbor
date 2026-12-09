
import struct
import zlib
import json
import sys, re, os

# Find and append run script run dir to module search path
ABS_PATH = os.path.dirname(os.path.abspath(__file__))
sys.path.append("{}/../lexbor/".format(ABS_PATH))

import LXB

def entities_bst(tmp_name, save_name, json_filename):
    print(ABS_PATH)
    index = entities_bst_load(os.path.join(ABS_PATH, json_filename))
    bst = entities_bst_create(index);
    name = "lxb_html_tokenizer_res_entities_sbst"
    result = ["#ifdef LXB_PACK_HTML_ENTITIES\n", packed_entities(name, bst),
              "#else\n", *entities_bst_result(name, bst), "#endif\n"]

    lxb_temp = LXB.Temp(os.path.join(ABS_PATH, tmp_name), os.path.join(ABS_PATH, save_name))
    lxb_temp.pattern_append("%%BODY%%", ''.join(result))

    lxb_temp.build()
    lxb_temp.save()

    # entities_bst_print(bst)
    print(''.join(lxb_temp.buffer))

    print("Saved to {}".format(lxb_temp.fn_to_save))
    print("Done!")


def entities_bst_load(json_filename):
    jdata = json.load(open(json_filename))
    index = {}

    for name in jdata:
        entities_bst_create_layer(name, jdata[name], index)

    return index

def entities_bst_save(json_filename):
    jdata = json.load(open(json_filename))
    index = {}

    for name in jdata:
        entities_bst_create_layer(name, jdata[name], index)

    return index

def entities_bst_create_layer(name, entry, index):
    chars = list(name)
    last = len(chars)

    for pos in range(1, last):
        char = chars[pos]

        if char not in index:
            index[char] = {'next': {}, 'values': []}

        if pos == (last - 1):
            index[char]['values'].append(entry);

        index = index[char]['next']

def entities_bst_create(index):
    bst = {}
    bst[0] = ["\0", 0, 0, 0, None]

    begin = 1
    idx = end = entities_bst_create_tree(index, bst, begin)

    stack = []
    while True:
        while begin < end:
            if len(bst[begin][5]) != 0:
                index = bst[begin][5]

                bst[begin][5] = 0
                bst[begin][3] = idx

                stack.append([begin + 1, end])

                begin = idx
                end = idx = entities_bst_create_tree(index, bst, idx)

            else:
                begin = begin + 1

        if len(stack) == 0:
            break

        entry = stack.pop();
        begin = entry[0]
        end = entry[1]

    return bst

def entities_bst_create_tree(index, bst, idx):
    keys = list(index.keys())
    keys.sort()

    optv = []
    inr = -1

    while len(keys):
        split = entities_bst_split(keys);

        idx_left = idx + 2 if len(split[1]) != 0 else 0
        idx_right = idx + 1 if len(split[2]) != 0 else 0

        if idx_right == 0 and idx_left != 0:
            idx_left = idx_left - 1

        inr = bst[inr][2] if inr in bst else idx

        assert len(index[ split[0] ]['values']) < 2, 'Double values'

        if len(index[ split[0] ]['values']) == 0:
            value = None
        else:
            value = index[split[0]]['values'][0]['characters'].encode("utf-8")

        #           key     , left    , right    , next, value,
        bst[inr] = [split[0], idx_left, idx_right,    0, value,
                    index[ split[0] ]['next'] ]

        if len(split[2]) != 0:
            optv.append([split[2], inr])

        if idx_left:
            idx = idx_left

        inr = -1
        keys = split[1]

        if len(keys) == 0:
            if len(optv) == 0:
                break

            entry = optv.pop()
            keys = entry[0];
            inr = entry[1];

    return idx + 1


def c_bytes(name, data):
    lines = ["static const unsigned char {}[] = {{".format(name)]
    for pos in range(0, len(data), 16):
        lines.append("    " + ", ".join("0x%02x" % v for v in data[pos:pos + 16]) + ",")
    return "\n".join(lines + ["};\n"])


def packed_entities(name, bst):
    # The string pool keeps the original NUL-terminated UTF-8 values.
    pool = bytearray(b"\0")
    offsets = {None: 0}
    records = bytearray()
    for i in range(len(bst)):
        key, left, right, child, value = bst[i][:5]
        if value not in offsets:
            offsets[value] = len(pool)
            pool.extend(value + b"\0")
        records.extend(struct.pack("<BBHHHH", ord(key), len(value or b""),
                                   offsets[value], left, right, child))

    encoder = zlib.compressobj(9, wbits=-15)
    packed = encoder.compress(records) + encoder.flush()
    if zlib.decompress(packed, -15) != records:
        raise ValueError("HTML entity DEFLATE round trip failed")

    return (c_bytes(name + "_values", pool) + c_bytes(name + "_deflate", packed)
            + "static lexbor_sbst_entry_static_t %s[%d];\n" % (name, len(bst)))


def entities_bst_split(keys):
    srt = int(len(keys) / 2)
    return [keys[srt], keys[0:srt], keys[srt + 1:len(keys)]]


def entities_bst_result(name, bst):
    result = ["static const lexbor_sbst_entry_static_t {}[] =\n".format(name), "{\n\t"]
    for idx in range(len(bst)):
        key, left, right, child, value = bst[idx][:5]
        # LXB.Temp consumes one level of backslash escaping.
        literal = "NULL" if value is None else '"' + "".join(
            "\\\\x%02x" % byte for byte in value) + '"'
        result.append("{{0x{:02x}, {}, {}, {}, {}, {}}}".format(
            ord(key), literal, len(value or b""), left, right, child))
        if idx + 1 == len(bst):
            result.append("\n};\n")
        else:
            result.append(",\n\t" if idx % 2 else ", ")

    return result


def entities_bst_print(bst):
    entries = list(bst.keys());
    entries.sort()

    result = []

    for idx in entries:
        print("{}: {{'{}', {}, {}, {}, {}, {}}}"
              .format(idx, bst[idx][0], bst[idx][4], bst[idx][4].count('\\x'),
                      bst[idx][1], bst[idx][2], bst[idx][3]));

    return result


if __name__ == "__main__":
    entities_bst("tmp/tokenizer_res.h",
                 "../../../source/lexbor/html/tokenizer/res.h",
                 "data/entities.json");
