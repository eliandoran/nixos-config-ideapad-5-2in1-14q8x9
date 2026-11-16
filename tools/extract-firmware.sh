# Copy the 83GH's Lenovo DSP and GPU firmware out of a Windows install.
#
# Usage: extract-firmware WINDOWS_ROOT DESTINATION
#
# WINDOWS_ROOT is the root of the Windows partition: /mnt/c under WSL, or
# wherever it is mounted (read-only is enough). DESTINATION must not exist yet,
# or be empty. Only reads under WINDOWS_ROOT; only writes under DESTINATION.
#
# Windows keeps every driver version it has installed in its DriverStore, one
# folder per package and version. For each package this takes the folder whose
# INF declares the highest DriverVer, as the IdeaPad Slim 5x (83HL) and Surface
# Pro 11 projects do.

if [ $# -ne 2 ]; then
  echo "usage: extract-firmware WINDOWS_ROOT DESTINATION" >&2
  exit 2
fi

store="$1/Windows/System32/DriverStore/FileRepository"
dst=$2

if [ ! -d "$store" ]; then
  echo "no DriverStore at $store; is WINDOWS_ROOT the root of the Windows partition?" >&2
  exit 1
fi
if [ -e "$dst" ] && [ -n "$(ls -A "$dst")" ]; then
  echo "$dst exists and is not empty; refusing to mix firmware versions" >&2
  exit 1
fi

# Driver package (INF name) and the files taken from it: the ones the device
# tree asks for. The packages also hold .jsn maps for a userspace pd-mapper,
# which the kernel's built-in one makes unnecessary. The CDSP firmware
# moved from qcsubsys_ext_cdsp8380 to qcnspmcdm_ext_cdsp8380; the newest
# qcsubsys_ext_cdsp8380 on the tested laptop carries none.
packages=(
  "qcsubsys_ext_adsp8380:qcadsp8380.mbn adsp_dtbs.elf"
  "qcnspmcdm_ext_cdsp8380:qccdsp8380.mbn cdsp_dtbs.elf"
  "qcdx8380:qcdxkmsucpurwa.mbn qcvss8380_pa.mbn"
)

# Print the DriverVer version of an INF. INFs are often UTF-16LE; dropping
# the NUL bytes turns their ASCII text into plain ASCII.
driver_version() {
  tr -d '\000\r' <"$1" |
    sed -n 's/^[[:space:]]*DriverVer[[:space:]]*=[^,]*,[[:space:]]*\([0-9.]*\).*/\1/Ip' |
    head -n 1
}

# Print the DriverStore folder holding the newest version of a package.
newest() {
  local inf=$1 dir version
  for dir in "$store/$inf.inf_arm64_"*/; do
    [ -f "$dir/$inf.inf" ] || continue
    version=$(driver_version "$dir/$inf.inf")
    echo "${version:-0} $dir"
  done | sort -V | tail -n 1 | cut -d ' ' -f 2-
}

mkdir -p "$dst"
for entry in "${packages[@]}"; do
  inf=${entry%%:*}
  dir=$(newest "$inf")
  if [ -z "$dir" ]; then
    echo "no $inf package in the DriverStore" >&2
    exit 1
  fi
  echo "$inf: $(basename "$dir") (DriverVer $(driver_version "$dir/$inf.inf"))"
  read -ra files <<<"${entry#*:}"
  for f in "${files[@]}"; do
    if [ ! -f "$dir/$f" ]; then
      echo "$f is missing from $dir" >&2
      exit 1
    fi
    install -m 644 "$dir/$f" "$dst/$f"
  done
done

(cd "$dst" && sha256sum -- * >SHA256SUMS)
echo "Wrote the firmware and its SHA256SUMS to $dst. Keep them out of public repositories."
