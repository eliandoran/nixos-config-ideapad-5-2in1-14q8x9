# The 83GH's device tree, and the initrd drivers it makes necessary.
#
# The platform boots from a device tree (platform.nix), and mainline has none
# for this model yet. The one used here is Jens Glathe's, from his kernel tree
# for Snapdragon X laptops: arch/arm64/boot/dts/qcom/
# x1p42100-lenovo-ideapad-5-2in1.dts in jglathe/linux_ms_dev_kit, branch
# jg/ubuntu-qcom-x1e-7.3.y, commit 86ad929. It is fetched unmodified, so its
# licence and copyright header come with it: BSD-3-Clause, Copyright (c) 2023
# Qualcomm Innovation Center, Inc., (c) 2024 Linaro Limited, (c) 2025 Jens
# Glathe. Changes to it go in as overlays (hardware.deviceTree.overlays), as
# the kernel fixes do, not as edits to the file.
#
# It is compiled on its own against the dtsi files of the kernel being booted
# and added beside that kernel's own DTBs, so the kernel is not rebuilt and the
# stock one still comes from the binary cache. A kernel update that renames a
# label the file refers to breaks this build, not the boot.
{
  config,
  pkgs,
  ...
}:

let
  kernel = config.boot.kernelPackages.kernel;
  dtbName = "qcom/x1p42100-lenovo-ideapad-5-2in1.dtb";

  source = pkgs.fetchurl {
    url = "https://raw.githubusercontent.com/jglathe/linux_ms_dev_kit/86ad929c9d20d980e5b68ebf6de43b4bc0523d53/arch/arm64/boot/dts/qcom/x1p42100-lenovo-ideapad-5-2in1.dts";
    hash = "sha256-+2Mvc38M3UbiU4LskiRAZo6zaJ/XHVfRYLyzJ8Cnfq4=";
  };

  dtbs =
    pkgs.runCommandCC "dtbs-${kernel.version}-ideapad-83gh"
      { nativeBuildInputs = [ pkgs.buildPackages.dtc ]; }
      ''
        tar -xf ${kernel.src} --strip-components=1 --wildcards \
          '*/arch/arm64/boot/dts' '*/include/dt-bindings' '*/include/uapi' \
          '*/scripts/dtc/include-prefixes'

        cp -r ${kernel}/dtbs $out
        chmod -R u+w $out

        $CC -E -nostdinc -undef -D__DTS__ -x assembler-with-cpp \
          -I arch/arm64/boot/dts/qcom -I scripts/dtc/include-prefixes \
          ${source} -o board.dts.pre
        # -@ keeps the labels, which overlays need. The kernel's own dtbs build
        # suppresses the unique_unit_address warning too.
        dtc -I dts -O dtb -@ -Wno-unique_unit_address \
          -o $out/${dtbName} board.dts.pre
      '';
in
{
  # Plain definitions, so that they win over modules for related laptops that
  # set their own with mkDefault (x1e-nixos-config does).
  hardware.deviceTree = {
    name = dtbName;
    dtbSource = dtbs;
  };

  # Drivers for parts this device tree describes that platform.nix does not
  # cover. Each one is loaded on the running 83GH (lsmod).
  boot.initrd.availableKernelModules = [
    # The NXP PTN3222 eUSB2 repeaters and the USB PHY in front of the USB-A
    # and multiport controller, to reach a USB stick in stage 1.
    "phy_nxp_ptn3222"
    "phy_qcom_qmp_usb"
    "gpio_sbu_mux"

    # msm binds only once the bridge chain of every DisplayPort output is
    # present, and DP2 goes through the PS185HDM HDMI bridge. Without these
    # the internal panel stays dark in stage 1 as well.
    "simple_bridge"
    "display_connector"
  ];
}
