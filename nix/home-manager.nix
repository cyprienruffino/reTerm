# reTerm's home-manager module, for reNix (https://github.com/cyprienruffino/reNix),
# as the flake's homeModules.default:
#
#   programs.reterm = {
#     enable = true;
#     settings = { keymap = "auto"; auto-refresh = 1024; };
#   };
#
# settings become ~/.config/reterm/config.toml (see the README for the
# keys). Left empty, reTerm writes its own default file on its first start.
#
# reNix builds reTerm (package.nix) and the libraries it links against,
# libghostty-vt (ghostty-vt.nix) and rMlib-Paper-Pro (rmlib-paper-pro: its
# source, the flake's input), and installs reTerm as an AppLoad app.
{ rmlib-paper-pro }:

{ config, lib, pkgs, ... }:

let
  cfg = config.programs.reterm;
  toml = pkgs.formats.toml { };
in
{
  options.programs.reterm = {
    enable = lib.mkEnableOption "reTerm, the terminal";
    package = lib.mkOption {
      type = lib.types.package;
      default = config.remarkable.packages.reterm.package;
      defaultText = lib.literalMD "reNix's build of package.nix";
      description = "reTerm's app folder, as a package";
    };
    settings = lib.mkOption {
      type = toml.type;
      default = { };
      example = { layout = "qwerty"; keymap = "auto"; auto-rotate = true; };
      description = "reTerm's config.toml";
    };
  };

  config = lib.mkIf cfg.enable {
    remarkable.packages = {
      reterm.recipe = ../package.nix;
      ghostty-vt = { recipe = ./ghostty-vt.nix; library = true; };
      rmlib-paper-pro = { recipe = "${rmlib-paper-pro}/package.nix"; library = true; };
    };
    remarkable.appload.apps.reterm.package = cfg.package;
    xdg.configFile."reterm/config.toml" = lib.mkIf (cfg.settings != { }) {
      source = toml.generate "reterm-config.toml" cfg.settings;
    };
  };
}
