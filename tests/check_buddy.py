"""Randomized comparison with a page-ownership model; run from the repo root."""
import ctypes
import random
import subprocess
import tempfile
from pathlib import Path


with tempfile.TemporaryDirectory() as directory:
    library = str(Path(directory) / "buddy.so")
    subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-O2", "-shared", "-fPIC", "buddy.c", "-o", library], check=True)
    api = ctypes.CDLL(library)
    api.init_page.argtypes = [ctypes.c_void_p, ctypes.c_int]
    api.alloc_pages.argtypes = [ctypes.c_int]
    api.alloc_pages.restype = ctypes.c_void_p
    api.return_pages.argtypes = [ctypes.c_void_p]
    api.query_ranks.argtypes = [ctypes.c_void_p]
    api.query_page_counts.argtypes = [ctypes.c_int]
    rng = random.Random(1848)

    for count in [1, 2, 3, 7, 16, 31, 64, 127, 257, 32768, 65537]:
        pool = ctypes.create_string_buffer(count * 4096)
        base = ctypes.addressof(pool)
        assert api.init_page(base, count) == 0
        owned = [0] * count
        allocations = {}

        def free_blocks():
            blocks = []
            index = 0
            while index < count:
                if owned[index]:
                    index += 1
                    continue
                rank = 1
                while rank < 16:
                    size = 1 << rank
                    if index % size or index + size > count:
                        break
                    if any(owned[index:index + size]):
                        break
                    rank += 1
                blocks.append((index, rank))
                index += 1 << (rank - 1)
            return blocks

        for step in range(1500 if count < 1000 else 100):
            blocks = free_blocks()
            if allocations and rng.randrange(3) == 0:
                start = rng.choice(list(allocations))
                rank = allocations.pop(start)
                assert api.return_pages(base + start * 4096) == 0
                assert api.return_pages(base + start * 4096) == -22
                owned[start:start + (1 << (rank - 1))] = [0] * (1 << (rank - 1))
            else:
                rank = rng.randint(1, 17)
                address = api.alloc_pages(rank)
                if rank == 17:
                    assert address == ctypes.c_void_p(-22).value
                elif not any(r >= rank for _, r in blocks):
                    assert address == ctypes.c_void_p(-28).value
                else:
                    start = (address - base) // 4096
                    size = 1 << (rank - 1)
                    assert address == base + start * 4096
                    assert start % size == 0 and 0 <= start <= count - size
                    assert not any(owned[start:start + size])
                    allocations[start] = rank
                    owned[start:start + size] = [rank] * size
                    if size > 1:
                        assert api.return_pages(address + 4096) == -22
            expected_ranks = owned[:]
            expected_counts = [0] * 17
            for start, rank in free_blocks():
                expected_counts[rank] += 1
                size = 1 << (rank - 1)
                expected_ranks[start:start + size] = [rank] * size
            for rank in range(1, 17):
                assert api.query_page_counts(rank) == expected_counts[rank]
            for index in rng.sample(range(count), min(count, 20)):
                assert api.query_ranks(base + index * 4096) == expected_ranks[index]
            for invalid in [0, base - 4096, base + 1, base + count * 4096]:
                assert api.return_pages(invalid) == -22
                assert api.query_ranks(invalid) == -22
        for start in allocations:
            assert api.return_pages(base + start * 4096) == 0
        assert sum(api.query_page_counts(r) * (1 << (r - 1))
                   for r in range(1, 17)) == count
    print("Randomized buddy checks passed for 11 pool sizes.")
