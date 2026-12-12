"""Which #include edges make a header reach so many .cpp files?

usage: python include_fanout.py <src_dir> <target_header_suffix> [extra_include_dir ...]
example: python include_fanout.py src entities/body/body.h

Reads every #include under <src_dir> (ignores #if, so it slightly over-counts), then reports
  1. how many .cpp files reach the target, and example include chains
  2. each header that includes the target directly, with how many .cpp files use it
  3. a greedy list of edges to cut: the order that removes the target from the most .cpp files
"""
import os
import re
import sys
from collections import deque

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def load(src):
    files = {}
    for root, _, names in os.walk(src):
        for name in names:
            if name.endswith(('.h', '.hpp', '.cpp')):
                files[os.path.normpath(os.path.join(root, name))] = None
    return files


def build_graph(files, roots):
    graph = {}
    for path in files:
        with open(path, encoding='utf-8', errors='ignore') as handle:
            text = handle.read()
        edges = set()
        for name in INCLUDE.findall(text):
            for base in [os.path.dirname(path)] + roots:
                resolved = os.path.normpath(os.path.join(base, name))
                if resolved in files:
                    edges.add(resolved)
                    break
        graph[path] = edges
    return graph


def reach(graph, start, removed):
    seen, queue, parent = {start}, deque([start]), {}
    while queue:
        node = queue.popleft()
        for child in graph[node]:
            if (node, child) in removed or child in seen:
                continue
            seen.add(child)
            parent[child] = node
            queue.append(child)
    return seen, parent


def including(graph, units, target, removed):
    return [u for u in units if target in reach(graph, u, removed)[0]]


def main():
    src, suffix = sys.argv[1], sys.argv[2].replace('\\', '/')
    roots = [src] + sys.argv[3:]
    files = load(src)
    graph = build_graph(files, roots)
    units = sorted(p for p in graph if p.endswith('.cpp'))
    targets = [p for p in graph if p.replace('\\', '/').endswith(suffix)]
    if len(targets) != 1:
        sys.exit(f'expected one header ending in {suffix}, found {len(targets)}')
    target = targets[0]

    hit = including(graph, units, target, set())
    print(f'{len(hit)} of {len(units)} .cpp files reach {os.path.relpath(target, src)}\n')

    print('example chains (.cpp -> ... -> target):')
    for unit in hit[:5]:
        _, parent = reach(graph, unit, set())
        chain, node = [target], target
        while node != unit:
            node = parent[node]
            chain.append(node)
        print('  ' + ' -> '.join(os.path.relpath(p, src) for p in reversed(chain)))

    direct = sorted(p for p in graph if target in graph[p])
    print(f'\nheaders that include it directly ({len(direct)}), with .cpp files that reach each:')
    rows = []
    for header in direct:
        fan_in = len(including(graph, units, header, set())) if header.endswith(('.h', '.hpp')) else 1
        rows.append((fan_in, header))
    for fan_in, header in sorted(rows, reverse=True):
        print(f'  {fan_in:3d}  {os.path.relpath(header, src)}')

    print('\ngreedy cuts (remove this include and the target leaves this many .cpp files):')
    removed, remaining = set(), len(hit)
    for _ in range(8):
        best = None
        for header in direct:
            edge = (header, target)
            if edge in removed:
                continue
            left = len(including(graph, units, target, removed | {edge}))
            if best is None or left < best[0]:
                best = (left, edge)
        if best is None or best[0] >= remaining:
            break
        remaining = best[0]
        removed.add(best[1])
        print(f'  {remaining:3d} left after cutting {os.path.relpath(best[1][0], src)}')
    if remaining:
        print(f'\n{remaining} .cpp files still reach it by other routes; rerun after those cuts, or look at the chains above.')


main()