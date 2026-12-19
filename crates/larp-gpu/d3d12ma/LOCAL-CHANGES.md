# Local changes to D3D12 Memory Allocator

`D3D12MemAlloc.h` and `D3D12MemAlloc.cpp` are AMD's D3D12 Memory Allocator 3.3.0 as released, with the changes below. Each one is marked `larp:` in the code. `shim.cpp` is ours and is not part of the release. To update the allocator, take the new release and apply these changes again.

## The TLSF worst-case search is narrowed

`g_LarpTlsfNarrowSearch` (on unless `LARP_TEXHEAP_FAST_SEARCH` turns it off, `shim.cpp` `larp_d3d12ma_create`): the worst case of `BlockMetadata_TLSF::CreateAllocationRequest` looks only at the free lists that can hold the allocation. With it off the search is as released.

## Empty blocks can stay until the layer releases them

This change does nothing unless `g_LarpKeepEmptyBlocks` is set, which `larp_d3d12ma_create` does only with `LARP_KEEP_EMPTY_HEAPS=1`. It is off by default, and with it off `BlockVector::Free` runs the released code unchanged.

Upstream keeps at most one completely empty block per block vector and deletes the others in `BlockVector::Free`. It also deletes a block that empties while the process is over the system's budget, and deletes an empty last block when another block frees a piece. The layer's texture compaction (`crate::mips` `compact`) counts on that: a heap it empties goes back to the system.

With the flag set, `BlockVector::Free` never deletes a block. In LinkoArts the title read a freed texture seconds after it destroyed it, and when the heap had already been released the device was removed. The layer then releases empty blocks itself, once a frame, through the pool functions below (`shim.cpp` `larp_d3d12ma_keep_empty`), the block empty the longest first, down to a ceiling in bytes.

What changed in `BlockVector` and `NormalBlock`:

- `NormalBlock::m_EmptySinceMs` is the `GetTickCount64()` time at which the block last became empty. `Free` and `CreateBlock` set it, and only with the flag set.
- `BlockVector::Free` has a branch at its top for the flag: it frees the piece, notes the time if the block emptied, sorts the blocks and returns. `m_HasEmptyBlock` is still kept true while an empty block exists.
- `FindOldestEmptyBlock` finds the block that has been empty the longest and counts the empty blocks, in one pass over the blocks. `GetEmptyBlockCount` and `GetOldestEmptySince` call it under the read lock. `ReleaseOldestEmptyBlock` deletes that block under the write lock (the heap itself is released after the lock), never below the vector's minimum block count.

There is no count of empty blocks kept up to date as blocks empty and fill. A pass over a pool's blocks once a frame is cheap, and the released code paths stay untouched.

Defragmentation is not used by the layer and was not changed.

## Pool functions

`Pool` has three public functions that call the block vector's: `GetEmptyBlockCount`, `GetOldestEmptySince` and `ReleaseOldestEmptyBlock`. They are declared in `D3D12MemAlloc.h` with a `larp:` note.
