class DualAudio < Formula
  desc "Audio engines block of Dual Player: installs and updates all its engines"
  homepage "https://github.com/siriokds/homebrew-dual-audio"
  # A container: it builds nothing. Its version is the block's version, the one
  # the launcher shows; its dependencies are the engines. Homebrew always wants
  # a "url": this one is a tiny file kept in this same tap, so installing the
  # block downloads nothing (every clone of the tap already has it).
  url "file://#{Pathname.new(__dir__).parent}/block/dual-audio.txt"
  version "1.1.0"
  sha256 "1ffe2fec3fe0e13df94b47b6d4bcb8753f9940f4942a7903a3cfb87561866b3f"
  license "GPL-2.0-only" # this tap's LICENSE

  livecheck do
    skip "container of this tap's engines, versioned here"
  end

  depends_on "siriokds/dual-audio/dual-adplug"
  depends_on "siriokds/dual-audio/dual-gme"
  depends_on "siriokds/dual-audio/dual-libvgm"
  depends_on "siriokds/dual-audio/dual-openmpt"
  depends_on "siriokds/dual-audio/dual-sidplayfp"
  depends_on "siriokds/dual-audio/dual-stsound"
  depends_on "siriokds/dual-audio/dual-uade"

  def install
    pkgshare.install "dual-audio.txt"
  end

  test do
    assert_path_exists pkgshare/"dual-audio.txt"
  end
end
