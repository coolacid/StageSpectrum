#!/usr/bin/env python3
"""Import ISED television records and estimate coverage with Py1546.

Requires ruamel.yaml, numpy, matplotlib and Py1546 (https://github.com/eeveetza/Py1546).
"""
import argparse
import datetime
import contextlib
import io
import math
import os
import struct
from pathlib import Path
from zoneinfo import ZoneInfo

os.environ.setdefault('MPLCONFIGDIR', '/tmp/rf-p1546-matplotlib')
import numpy as np
if not hasattr(np, 'mat'):
    np.mat = np.asmatrix
from Py1546 import P1546
from ruamel.yaml import YAML
from ruamel.yaml.scalarstring import DoubleQuotedScalarString

# P.1546 calculations use the Py1546 reference implementation.
THRESHOLD = 41.0

def estimate(station):
    power = station.get('erp_average_w')
    height = station.get('effective_height_above_terrain_m')
    frequency = station.get('frequency_mhz')
    if not power or power <= 0 or height is None or not frequency or not 30 <= frequency <= 4000:
        return None, 'missing or invalid average ERP, height, or frequency'
    def field(distance):
        with contextlib.redirect_stdout(io.StringIO()):
            e, _ = P1546.bt_loss(frequency, 10, height, 10, 10, 'Rural', [distance], ['Land'], 0, 50, 0, power / 1000.0)
        value = float(e)
        if not math.isfinite(value):
            raise ValueError('non-finite result')
        return value
    try:
        low, high = 1.0, 1000.0
        if field(low) < THRESHOLD:
            return None, 'threshold falls below model search range of 1 km'
        if field(high) >= THRESHOLD:
            return None, 'threshold exceeds model search range of 1000 km'
        for _ in range(18):
            mid = (low + high) / 2
            if field(mid) >= THRESHOLD:
                low = mid
            else:
                high = mid
        return round((low + high) / 2, 1), None
    except (ValueError, ArithmeticError, IndexError, TypeError) as exc:
        return None, f'model error: {exc}'


PROVINCES = set('AB BC MB NB NL NS NT NU ON PE QC SK YT'.split())


def read_dbf(path):
    with path.open('rb') as f:
        header = f.read(32)
        count, header_size, record_size = struct.unpack_from('<IHH', header, 4)
        fields = []
        while True:
            first = f.read(1)
            if first == b'\r':
                break
            if not first:
                raise ValueError('Invalid DBF header')
            field = first + f.read(31)
            fields.append((field[:11].split(b'\0')[0].decode('ascii'), field[16]))
        if sum(length for _, length in fields) + 1 != record_size:
            raise ValueError('Invalid DBF record size')
        f.seek(header_size)
        for _ in range(count):
            record = f.read(record_size)
            if len(record) != record_size:
                raise ValueError('Truncated DBF')
            if record[0:1] == b'*':
                continue
            offset = 1
            row = {}
            for name, length in fields:
                row[name] = record[offset:offset + length].decode('cp1252').strip()
                offset += length
            yield row


def degrees(raw, west=False):
    n = int(raw)
    sign = -1 if n < 0 else 1
    n = abs(n)
    deg, rest = divmod(n, 10000)
    minute, second = divmod(rest, 100)
    if minute >= 60 or second >= 60:
        raise ValueError(f'Invalid DMS coordinate {raw}')
    return round(sign * (-1 if west else 1) * (deg + minute / 60 + second / 3600), 6)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('directory', type=Path)
    parser.add_argument('--output', type=Path, default=Path('data/tv-stations/CA.yaml'))
    args = parser.parse_args()
    source = args.directory / 'tvstatio.dbf'
    stations = {}
    skipped = 0
    for row in read_dbf(source):
        if row['BANNER'] != 'OP' or row['PROVINCE'] not in PROVINCES:
            continue
        try:
            channel = int(row['CHANNEL'])
            if not 2 <= channel <= 69:
                continue
            lat, lon = degrees(row['LATITUDE']), degrees(row['LONGITUDE'], west=True)
            if not (0 < lat <= 90 and -180 <= lon < 0):
                raise ValueError('invalid transmitter coordinates')
        except ValueError:
            skipped += 1
            continue
        call = row['CALL_SIGN']
        model_input = {'frequency_mhz': float(row['FREQUENCY']) if row['FREQUENCY'] else None,
                       'erp_average_w': int(row['ERPVAV']) if row['ERPVAV'] else None,
                       'effective_height_above_terrain_m': float(row['EHAATT']) if row['EHAATT'] else None}
        distance, _ = estimate(model_input)
        stations.setdefault(call, []).append({
            'station_name': None, 'province': DoubleQuotedScalarString(row['PROVINCE']), 'service_city': row['CITY'],
            'rf_channel': channel,
            'latitude': lat, 'longitude': lon,
            'coverage_distance_km': distance,
        })
    if not stations:
        raise ValueError('No stations extracted')
    # Preserve researched names and relay details for unchanged transmitter records.
    if args.output.exists():
        with args.output.open(encoding='utf-8') as f:
            previous = YAML(typ='safe').load(f) or {}
        for call, records in stations.items():
            for record in records:
                for old in previous.get('stations', {}).get(call, []):
                    if (record['latitude'], record['longitude'], record['rf_channel']) == (old['latitude'], old['longitude'], old['rf_channel']):
                        for key in ('station_name', 'rebroadcast', 'origin_call_sign'):
                            if key in old:
                                record[key] = old[key]
                        break
    data = {
        'created_date': datetime.datetime.now(ZoneInfo('America/Toronto')).date().isoformat(),
        'country': 'CA',
        'stations': dict(sorted(stations.items())),
    }
    y = YAML(); y.default_flow_style = False; y.indent(mapping=2, sequence=4, offset=2); y.width = 4096
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open('w', encoding='utf-8') as f:
        y.dump(data, f)
    print(f'{len(stations)} call signs, {sum(map(len, stations.values()))} records; {skipped} invalid records skipped')


if __name__ == '__main__':
    main()
