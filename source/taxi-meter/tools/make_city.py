#!/usr/bin/env python3
"""native/src/common/taxi_city.bin: which city or county (시·군, a metropolitan city as one) a position is in, for the
out-of-city surcharge (v1.9.0). A grid of about 200 m in the format of camera-data/make_dong.py ("DNG1"), whose names are
numbers here: the lowest 법정구역 code of the city. Read by taxi_city.c.

    pip install pyproj
    python3 -I tools/make_city.py <AL_D001_00_날짜.zip>      (국토교통부_일별법정구역정보, 이용허락범위 제한 없음; camera-data/README_ko.md)
"""
import importlib.util
import io
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "native", "src", "common", "taxi_city.bin")
METRO = {"11", "26", "27", "28", "29", "30", "31", "36"}


def city(code, name):
    """'경기도 수원시 장안구' -> one key for all of 수원"""
    words = name.split()
    if code[:2] in METRO:
        return code[:2]
    if code[:2] == "12" and words[-1].endswith("구"):      # 전남광주통합특별시: the districts are what was 광주
        return "12-광주"
    return code[:2] + next(w for w in words[1:] if w[-1] in "시군")


def main():
    spec = importlib.util.spec_from_file_location("make_dong", os.path.join(HERE, "..", "..", "camera-data", "make_dong.py"))
    dong = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(dong)
    z = zipfile.ZipFile(sys.argv[1])
    z = zipfile.ZipFile(io.BytesIO(z.read(next(n for n in z.namelist() if n.upper().endswith("(SIG).ZIP")))))
    stem = next(n[:-4] for n in z.namelist() if n.lower().endswith(".shp"))
    get = lambda e: z.read(stem + e) if stem + e in z.namelist() else b""
    features = dong.shapes_of(*(get(e) for e in (".shp", ".dbf", ".prj", ".cpg")))
    lowest = {}
    for f in features:
        p = f["properties"]
        p["key"] = city(p["A1"], p["A2"])
        lowest[p["key"]] = min(lowest.get(p["key"], "99999"), p["A1"])
    for f in features:
        f["properties"]["number"] = lowest[f["properties"]["key"]]
    data = dong.build(features, "number", 0.002)
    with open(OUT, "wb") as o:
        o.write(data)
    print("%s: %d bytes, %d districts, %d cities" % (os.path.basename(OUT), len(data), len(features), len(lowest)))


if __name__ == "__main__":
    main()
