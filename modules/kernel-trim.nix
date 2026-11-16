# A smaller kernel configuration, for when the kernel is built locally anyway.
#
# The stock kernel comes from the binary cache and stays the default. A
# kernel fix makes that impossible: the kernel is then compiled on the laptop,
# and nixpkgs' generic aarch64 configuration builds drivers for every arm64
# SoC and every PCI card, most of its 7735 modules useless here. This option
# turns those off, so that each test build of a patched kernel costs less.
# Off by default: turning it on alone forces a local build for no gain.
#
# What is off, and how it was established that the 83GH does not need it, is
# in docs/kernel-build.md. In short: the drivers loaded on a running 83GH
# (lsmod) and the built-in drivers bound to a device were checked against
# every subsystem below, and each one listed is for hardware that is neither
# in this laptop nor attachable to it over USB or USB-C, with the exceptions
# named in the comments. The approach is the one x1e-nixos-config and
# Tokor0/x1p42100-nixos use for their own kernels; the list is this
# repository's own.
{ config, lib, ... }:

let
  inherit (lib.kernel) no unset;

  # Other SoC families: their clock, pin, power and interconnect drivers, and
  # the device trees for their boards. The entries of
  # arch/arm64/Kconfig.platforms that nixpkgs enables, except ARCH_QCOM and
  # the ones that depend on another entry here and go with it.
  otherSocs = [
    "ARCH_ACTIONS"
    "ARCH_AIROHA"
    "ARCH_ALPINE"
    "ARCH_APPLE"
    "ARCH_ASPEED"
    "ARCH_AXIADO"
    "ARCH_BCM"
    "ARCH_BERLIN"
    "ARCH_BLAIZE"
    "ARCH_BST"
    "ARCH_CIX"
    "ARCH_EXYNOS"
    "ARCH_HISI"
    "ARCH_INTEL_SOCFPGA"
    "ARCH_K3"
    "ARCH_KEEMBAY"
    "ARCH_LG1K"
    "ARCH_MA35"
    "ARCH_MEDIATEK"
    "ARCH_MESON"
    "ARCH_MICROCHIP"
    "ARCH_MVEBU"
    "ARCH_NPCM"
    "ARCH_NXP"
    "ARCH_REALTEK"
    "ARCH_RENESAS"
    "ARCH_ROCKCHIP"
    "ARCH_SEATTLE"
    "ARCH_SOPHGO"
    "ARCH_SPRD"
    "ARCH_STM32"
    "ARCH_SUNXI"
    "ARCH_SYNQUACER"
    "ARCH_TEGRA"
    "ARCH_THUNDER"
    "ARCH_THUNDER2"
    "ARCH_UNIPHIER"
    "ARCH_VEXPRESS"
    "ARCH_VISCONTI"
    "ARCH_XGENE"
    "ARCH_ZYNQMP"
  ];

  # Hardware that is not in this laptop and cannot be attached to it.
  absent = [
    # PCI and PCIe graphics cards. Inside the laptop, PCIe only reaches the
    # NVMe drive and the Wi-Fi card. A graphics card in a USB4 enclosure is
    # the one way to attach one; whether that works on this SoC under Linux
    # is not known, and nobody has reported it.
    "DRM_AMDGPU"
    "DRM_NOUVEAU"
    "DRM_RADEON"
    "DRM_XE"

    # SATA and PATA controllers. USB disk enclosures do not use them: they
    # go through usb-storage or uas and the SCSI core, which stay.
    "ATA"

    # Wired network cards. USB network adapters are under USB_NET_DRIVERS,
    # which stays.
    "ETHERNET"

    # Server interconnects, raw flash chips, PCI capture and sound cards,
    # Intel Wi-Fi (PCIe only; USB Wi-Fi of other makes stays), SCSI host
    # adapters (USB storage needs only the SCSI core).
    "INFINIBAND"
    "MTD"
    "MEDIA_PCI_SUPPORT"
    "SND_PCI"
    "WLAN_VENDOR_INTEL"
    "SCSI_LOWLEVEL"

    # Unfinished drivers outside the normal review. None is loaded here.
    "STAGING"
  ];

  # Attachable over USB, but given up for build time: TV tuners, software
  # defined radio, and infrared remote receivers. An owner who needs one
  # leaves this option off.
  rareUsb = [
    "MEDIA_ANALOG_TV_SUPPORT"
    "MEDIA_DIGITAL_TV_SUPPORT"
    "MEDIA_SDR_SUPPORT"
    "RC_CORE"
  ];

  # Options that nixpkgs' common configuration sets and that the lines above
  # make unreachable. nixpkgs refuses a configuration that names an option
  # the kernel no longer offers, so they are unset. The list is what that
  # check reported for linux_latest 7.3.4; a newer kernel may add to it.
  unreachable = [
    "8139TOO_8129"
    "8139TOO_PIO"
    "AIC79XX_DEBUG_ENABLE"
    "AIC7XXX_DEBUG_ENABLE"
    "AIC94XX_DEBUG"
    "ATA_BMDMA"
    "ATA_SFF"
    "DINGHAI"
    "DRM_AMDGPU_CIK"
    "DRM_AMDGPU_SI"
    "DRM_AMDGPU_USERPTR"
    "DRM_AMD_ACP"
    "DRM_AMD_DC_FP"
    "DRM_AMD_DC_SI"
    "DRM_AMD_ISP"
    "DRM_AMD_SECURE_DISPLAY"
    "DRM_NOUVEAU_SVM"
    "DRM_VC4_HDMI_CEC"
    "FSL_MC_UAPI_SUPPORT"
    "HSA_AMD"
    "HSA_AMD_P2P"
    "INFINIBAND_IPOIB"
    "INFINIBAND_IPOIB_CM"
    "LIRC"
    "MEDIA_ATTACH"
    "MEDIA_CEC_RC"
    "MEGARAID_NEWGEN"
    "MT798X_WMAC"
    "MTD_COMPLEX_MAPPINGS"
    "NET_VENDOR_MEDIATEK"
    "ROCKCHIP_DW_HDMI_QP"
    "ROCKCHIP_DW_MIPI_DSI2"
    "SATA_MOBILE_LPM_POLICY"
    "SCSI_LOWLEVEL_PCMCIA"
    "SCSI_SAS_ATA"
    "STAGING_MEDIA"
    "SUN8I_DE2_CCU"
    "USB_XHCI_TEGRA"
  ];
in
{
  options.hardware.ideapad-83gh.kernel.trim = lib.mkEnableOption ''
    a smaller kernel configuration, without drivers for hardware this laptop
    cannot have. The kernel is then built locally instead of coming from the
    binary cache, so this is meant for systems that build a patched kernel
    anyway. See docs/kernel-build.md
  '';

  config = lib.mkIf config.hardware.ideapad-83gh.kernel.trim {
    boot.kernelPatches = [
      {
        name = "ideapad-83gh-trim";
        patch = null;
        # mkForce where nixpkgs' common configuration sets the option itself.
        structuredExtraConfig = lib.mapAttrs (_: lib.mkForce) (
          lib.genAttrs (otherSocs ++ absent ++ rareUsb) (_: no) // lib.genAttrs unreachable (_: unset)
        );
      }
    ];
  };
}
