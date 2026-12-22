# RetroCam A/B host preflight

Run on a host against **copies of regular files only**:

    python3 tools/retrocam_ab_preflight.py --disk-image test-ab.img --candidate-rootfs candidate.ext4 --active A

Active is an explicit operator assumption, not inferred from the host or
shared FAT boot files. Output identifies the inactive slot and required
capacity, preserving boot, active root, and RETRODATA. The validator
checks expected MBR order, nonoverlap, ext4 bounds and labels, and FAT32
signature. It does not inspect actual boot routing, verify bootability,
authenticate the candidate, check versions, assess kernel ABI
compatibility, or stage anything. It has no write mode and refuses
symlinks and non-regular inputs.

    python3 -B -m unittest discover -s tools -p test_retrocam_ab_preflight.py

Future integration needs an authenticated update bundle from an established
updater, actual Pi slot detection, controlled installation and boot recovery
tests. This tool does not replace any of those gates.
