# Build the directory the ADSP's sensor core reads through hexagonrpcd, from a
# Windows install on this laptop (docs/sensors.md).
#
# Usage: extract-sensors WINDOWS_ROOT DESTINATION
#
# WINDOWS_ROOT is the root of the Windows partition (read-only is enough).
# DESTINATION must not exist yet, or be empty; for
# hardware.ideapad-83gh.sensors it is /var/lib/ideapad-83gh/sensors, which
# needs root. Only reads under WINDOWS_ROOT; only writes under DESTINATION.
#
# Two sources: the sensor configuration package in the DriverStore (the newest
# version by DriverVer, as extract-firmware does), and the registry the DSP
# built under Windows, which holds this unit's factory calibration.
#
# Modification times are kept throughout: the registry records one per
# configuration file, and the DSP rebuilds the whole registry when they differ.

if [ $# -ne 2 ]; then
  echo "usage: extract-sensors WINDOWS_ROOT DESTINATION" >&2
  exit 2
fi

store="$1/Windows/System32/DriverStore/FileRepository"
registry="$1/Windows/System32/drivers/DriverData/QUALCOMM/fastRPC/persist/sensors/registry"
dst=$2

if [ ! -d "$store" ]; then
  echo "no DriverStore at $store; is WINDOWS_ROOT the root of the Windows partition?" >&2
  exit 1
fi
if [ ! -d "$registry/registry" ]; then
  echo "no sensor registry at $registry/registry; has Windows run on this laptop?" >&2
  exit 1
fi
if [ -e "$dst" ] && [ -n "$(ls -A "$dst")" ]; then
  echo "$dst exists and is not empty; refusing to mix versions" >&2
  exit 1
fi

# Print the DriverVer version of an INF. INFs are often UTF-16LE; dropping
# the NUL bytes turns their ASCII text into plain ASCII.
driver_version() {
  tr -d '\000\r' <"$1" |
    sed -n 's/^[[:space:]]*DriverVer[[:space:]]*=[^,]*,[[:space:]]*\([0-9.]*\).*/\1/Ip' |
    head -n 1
}

# The newest folder of the sensor configuration package, and its INF.
pkg=
best=
for dir in "$store"/qcsensorsconfigcrd8380.inf_arm64_*/; do
  inf=$(find "$dir" -maxdepth 1 -iname 'qcsensorsconfigcrd*.inf' | head -n 1)
  [ -n "$inf" ] || continue
  version=$(driver_version "$inf")
  if [ -z "$pkg" ] || [ "$(printf '%s\n%s\n' "$best" "${version:-0}" | sort -V | tail -n 1)" != "$best" ]; then
    pkg=$dir
    best=${version:-0}
  fi
done
if [ -z "$pkg" ]; then
  echo "no qcsensorsconfigcrd8380 package in the DriverStore" >&2
  exit 1
fi
echo "qcsensorsconfigcrd8380: $(basename "$pkg") (DriverVer $best)"

socinfo=(hw_platform platform_subtype platform_subtype_id platform_version revision soc_id)
for f in sns_reg_config json.lst "${socinfo[@]}"; do
  if [ ! -f "$pkg/$f" ]; then
    echo "$f is missing from $pkg" >&2
    exit 1
  fi
done
for f in sns_reg_version parsed_file_list.csv; do
  if [ ! -f "$registry/$f" ]; then
    echo "$f is missing from $registry" >&2
    exit 1
  fi
done

mkdir -p "$dst/sensors/config" "$dst/sensors/persist/registry" "$dst/socinfo"

# Configuration: every JSON the package maps to /vendor/etc/sensors/config, and
# the list of them. The package also carries camera tuning files (.pb), which
# Windows maps elsewhere and the sensor core never asks for.
cp -p "$pkg"/*.json "$pkg/json.lst" "$dst/sensors/config/"
cp -p "$pkg/sns_reg_config" "$dst/sensors/sns_reg.conf"
for f in "${socinfo[@]}"; do
  cp -p "$pkg/$f" "$dst/socinfo/$f"
done

# The registry Windows' DSP left behind.
cp -p "$registry"/registry/* "$dst/sensors/persist/registry/"
cp -p "$registry/sns_reg_version" "$registry/parsed_file_list.csv" "$dst/sensors/persist/"

# The package's text files have CRLF line endings. The DSP keeps the CR in
# the paths it reads from these, and then finds nothing. The JSONs and the
# registry entries are fine as they are.
for f in "$dst/sensors/sns_reg.conf" "$dst/sensors/config/json.lst" "$dst"/socinfo/*; do
  tmp=$(mktemp "$f.XXXXXX")
  tr -d '\r' <"$f" >"$tmp"
  touch -r "$f" "$tmp"
  chmod --reference="$f" "$tmp"
  mv "$tmp" "$f"
done

chmod -R u+w,go-w "$dst"
echo "Wrote $(find "$dst/sensors/config" -type f | wc -l) configuration files and $(find "$dst/sensors/persist/registry" -type f | wc -l) registry entries to $dst."
echo "The registry holds this laptop's calibration. Keep it out of public repositories."
