class DualAudio < Formula
  desc "Audio engines block of Dual Player: installs and updates all its engines"
  homepage "https://github.com/siriokds/homebrew-dual-audio"
  # A container: it builds nothing. Its version is the block's version, the one
  # the launcher shows; its dependencies are the engines. Homebrew always wants
  # a "url": this one is a tiny file kept in this same tap, so installing the
  # block downloads nothing (every clone of the tap already has it).
  url "file://#{Pathname.new(__dir__).parent}/block/dual-audio.txt"
  version "1.0.1"
  sha256 "65ff8c22b1656b1903dc81ba6878880c2b2241a3238eeba90e4be377d0a39bbf"
  license "GPL-2.0-only" # this tap's LICENSE

  livecheck do
    skip "container of this tap's engines, versioned here"
  end

  depends_on "siriokds/dual-audio/dual-adplug"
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
