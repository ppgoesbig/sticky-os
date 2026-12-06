#!/usr/bin/env python3
"""Fork (v1.16): the Subway app's stations, from MTA's static GTFS for the subway.

    curl -o gtfs_subway.zip https://rrgtfsfeeds.s3.amazonaws.com/gtfs_subway.zip
    unzip gtfs_subway.zip -d gtfs
    python3 stations.py gtfs > ../../sticky-os/subway_stations.h

Writes two tables: every station (parent stop) by id, for the names of
trains' last stops; and the stations as a rider picks them, a complex
(Times Sq-42 St: 127, 725, 902, A27, R16) as one, with the lines that stop there.
"""
import csv, os, sys
from collections import defaultdict, Counter

# Express variants are their line; shuttles keep their ids (GS, FS, H: their feeds differ), shown as S.
ROUTE_SHOWN = {'6X': '6', '7X': '7', 'FX': 'F'}
ORDER = ['1', '2', '3', '4', '5', '6', '7', 'A', 'C', 'E', 'B', 'D', 'F', 'M', 'G', 'J', 'Z', 'L', 'N', 'Q', 'R', 'W', 'GS', 'FS', 'H', 'SI']


def main():
    d = sys.argv[1]
    rd = lambda n: list(csv.DictReader(open(os.path.join(d, n), encoding='utf-8-sig')))
    stops = rd('stops.txt')
    parents = {s['stop_id']: s['stop_name'] for s in stops if s['location_type'] == '1'}
    where = {s['stop_id']: (float(s['stop_lat']), float(s['stop_lon'])) for s in stops if s['location_type'] == '1'}
    # Which routes stop at each station.
    trip_route = {t['trip_id']: t['route_id'] for t in rd('trips.txt')}
    routes = defaultdict(set)
    with open(os.path.join(d, 'stop_times.txt'), encoding='utf-8-sig') as f:
        for r in csv.DictReader(f):
            rt = trip_route.get(r['trip_id'])
            if rt:
                routes[r['stop_id'][:-1] if r['stop_id'][-1] in 'NS' else r['stop_id']].add(ROUTE_SHOWN.get(rt, rt))
    # Complexes: stations joined by a transfer.
    group = {p: p for p in parents}
    def find(p):
        while group[p] != p:
            group[p] = group[group[p]]
            p = group[p]
        return p
    for t in rd('transfers.txt'):
        a, b = t['from_stop_id'], t['to_stop_id']
        if a != b and a in group and b in group:
            group[find(a)] = find(b)
    members = defaultdict(list)
    for p in parents:
        members[find(p)].append(p)
    def key(r):
        return (ORDER.index(r) if r in ORDER else 99, r)
    complexes = []
    for ids in members.values():
        ids.sort()
        rs = set().union(*(routes[i] for i in ids))
        if not rs:
            continue
        # The name: the longest of its stations' (Times Sq-42 St over 42 St-Port Authority)? The commonest, then the shortest.
        names = Counter(parents[i] for i in ids)
        name = sorted(names, key=lambda n: (-names[n], len(n)))[0]
        if len(ids) > 1:
            name = max((parents[i] for i in ids), key=lambda n: (('Times Sq' in n) * 2 + (n.count('-') > 0), -len(n)))
        complexes.append((name, ids, sorted(rs, key=key)))
    complexes.sort(key=lambda c: (c[0].lower(), c[1]))
    print('// Fork (v1.16): NYC subway stations, from MTA\'s static GTFS (firmware/tools/subway/stations.py).')
    print('// Written by that script: don\'t edit. %d stations, %d complexes.' % (len(parents), len(complexes)))
    print('#pragma once')
    print('#include <stdint.h>')
    print('struct SubwayStop { const char *id, *name; };  // every station, by id: a train\'s last stop')
    print('static const SubwayStop SUBWAY_STOPS[] = {')
    for i in sorted(parents):
        print('  {"%s", "%s"},' % (i, parents[i].replace('"', '\\"')))
    print('};')
    print('// as riders pick them: ids and routes space-separated; where (v1.17), the middle of its stations, in 1e-5 degrees')
    print('struct SubwayStation { const char *name, *ids, *routes; int32_t lat, lon; };')
    print('static const SubwayStation SUBWAY_STATIONS[] = {')
    for name, ids, rs in complexes:
        lat = sum(where[i][0] for i in ids) / len(ids)
        lon = sum(where[i][1] for i in ids) / len(ids)
        print('  {"%s", "%s", "%s", %d, %d},' % (name.replace('"', '\\"'), ' '.join(ids), ' '.join(rs), round(lat * 1e5), round(lon * 1e5)))
    print('};')


main()
