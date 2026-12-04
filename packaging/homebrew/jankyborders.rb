# JankyBorders fork by Metal-Snake, installed as the command "borders".
class Jankyborders < Formula
  desc "Window border system for macOS with themes and dark/light mode support"
  homepage "https://github.com/Metal-Snake/JankyBorders"
  url "https://github.com/Metal-Snake/JankyBorders/archive/refs/tags/v2.3.0.tar.gz"
  sha256 "cb17b60b1920a8fc784338903c69099b7bf2c8506ed9308625d30921ea75c80f"
  license "GPL-3.0-only"
  head "https://github.com/Metal-Snake/JankyBorders.git", branch: "main"

  livecheck do
    url :stable
    strategy :github_latest
  end

  depends_on macos: :sonoma

  conflicts_with "felixkratz/formulae/borders", because: "both install the `borders` command"

  # The makefile links private macOS frameworks (SkyLight); Homebrew's
  # compiler shims would get in the way.
  env :std

  def install
    ENV.delete("CFLAGS")
    ENV.delete("LDFLAGS")
    system "make"
    # Ad-hoc signature, so macOS keeps permissions such as Accessibility
    # attached to the same binary.
    system "codesign", "--force", "-s", "-", "bin/borders"
    bin.install "bin/borders"
    man1.install "docs/borders.1"
    pkgshare.install "themes"
  end

  # brew upgrade replaces the program but leaves a running service on the
  # old one; restart it, if it is loaded, so fixes take effect at once.
  # Steps may not call Ruby (Process.uid, plist_name), so the shell looks up
  # the user id. Newer Homebrew names the service sh.brew.jankyborders,
  # older homebrew.mxcl.jankyborders; launchctl fails for a label that is
  # not loaded, which is fine.
  post_install_steps do
    run "/bin/sh",
        args:         ["-c", <<~SH],
          uid=$(/usr/bin/id -u)
          for label in sh.brew.jankyborders homebrew.mxcl.jankyborders; do
            /bin/launchctl kickstart -k "gui/$uid/$label" 2>/dev/null
          done
          exit 0
        SH
        must_succeed: false,
        print_stderr: false
  end

  service do
    run opt_bin/"borders"
    environment_variables PATH: std_service_path_env, LANG: "en_US.UTF-8"
    keep_alive true
    process_type :interactive
    log_path var/"log/jankyborders/borders.out.log"
    error_log_path var/"log/jankyborders/borders.err.log"
  end

  def caveats
    <<~EOS
      Pick a theme from a list with
        borders theme
      Your own themes live in ~/.config/borders/themes; the built-in ones in
      #{opt_pkgshare}/themes are selected as builtin/<name>, e.g.
        borders theme builtin/hacker/gibson
      Copy one into your folder to change it.
      After each upgrade, borders asks once for the Accessibility permission
      (Device Control and Data Access on macOS 27): switch borders on, and
      remove the entries of older versions. a11y_prompt=off in
      ~/.config/borders/config never asks.
      An existing bordersrc is still read, but deprecated: move it into the
      themes folder. Old configuration scripts are converted, not run.
    EOS
  end

  test do
    assert_match "borders-v#{version}", shell_output("#{bin}/borders --version")
  end
end
