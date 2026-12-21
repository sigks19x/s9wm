project('s9wm', ['c'],
  version : '0.1.0',
)

subdir('protocols')

is_nixos = false
os_release = run_command('cat', '/etc/os-release', check: false)
if os_release.returncode() == 0
    if os_release.stdout().contains('ID=nixos')
        is_nixos = true
    endif
endif

prefix = get_option('prefix')
sysconfdir = get_option('sysconfdir')

# If sysconfdir starts with prefix, strip the prefix.
if sysconfdir.startswith(prefix) and not is_nixos
  sysconfdir = sysconfdir.substring(prefix.length())
  # Ensure sysconfdir is an absolute path.
  if not sysconfdir.startswith('/')
    sysconfdir = '/' + sysconfdir
  endif
endif

cc = meson.get_compiler('c')
libm = cc.find_library('m')
libdrm = dependency('libdrm')
xcb = dependency('xcb', required : get_option('xwayland'))
xlibs = dependency('xcb-icccm', required : get_option('xwayland'))
xcb_randr = dependency('xcb-randr', required : get_option('xwayland'))
wayland_server_dep = dependency('wayland-server',version: '>=1.23.1')
wlroots_dep = dependency('wlroots-0.20',version: '>=0.20.0')
xkbcommon_dep = dependency('xkbcommon')
libinput_dep = dependency('libinput',version: '>=1.27.1')
libwayland_client_dep = dependency('wayland-client')
pcre2_dep = dependency('libpcre2-8')
libscenefx_dep = dependency('scenefx-0.5',version: '>=0.5.0')
pixman_dep = dependency('pixman-1')
cjson_dep = dependency('libcjson')
pangocairo_dep = dependency('pangocairo')
# optional: report the session lock to logind (systemd or elogind)
sdbus_dep = dependency('libsystemd', required : false)
if not sdbus_dep.found()
  sdbus_dep = dependency('libelogind', required : false)
endif

# version info
git = find_program('git', required : false)
is_git_repo = false

# check if current directory is a git repo
if git.found()
  git_status = run_command(git, 'rev-parse', '--is-inside-work-tree', check : false)
  if git_status.returncode() == 0 and git_status.stdout().strip() == 'true'
    is_git_repo = true
  endif
endif

if is_git_repo
  # if current directory is a git repo, get commit hash and latest tag
  commit_hash = run_command(git, 'rev-parse', '--short', 'HEAD', check : false).stdout().strip()
  latest_tag = meson.project_version()
  version_with_hash = '@0@(@1@)'.format(latest_tag, commit_hash)
else
  # if not a git repo, use project version and "release" string
  commit_hash = 'release'
  latest_tag = meson.project_version()
  version_with_hash = '@0@(@1@)'.format(latest_tag, commit_hash)
endif

# define compilation args
c_args = [
  '-g',
  '-O2',
  '-U_FORTIFY_SOURCE',
  '-Wno-unused-function',
  '-Wno-unused-parameter',
  '-Wno-unused-result',
  '-DWLR_USE_UNSTABLE',
  '-D_POSIX_C_SOURCE=200809L',
  '-DVERSION="@0@"'.format(version_with_hash),
  '-DSYSCONFDIR="@0@"'.format('/etc'),
]

# add debug args only when debug option is enabled
if get_option('asan')
  c_args += [
    '-fsanitize=address',
    '-fno-omit-frame-pointer',
    '-fno-optimize-sibling-calls'
  ]
endif

if xcb.found() and xlibs.found()
  c_args += '-DXWAYLAND'
endif

if sdbus_dep.found()
  c_args += '-DHAVE_SDBUS'
endif

# define link args
link_args = []
if get_option('asan')
  link_args += '-fsanitize=address'
endif

# Auto-include every .c file under src/ (recursively) so new source files
# are picked up at `meson setup` time without editing this file.
# NOTE: s9msg/s9msg.c lives outside src/ on purpose (separate binary, own main()).
find = find_program('find')
s9wm_sources = files(run_command(find, 'src', '-name', '*.c', check: true).stdout().split())

s9wm_inc = include_directories('.', 'include')

s9wm_exe = executable('s9wm',
  s9wm_sources,

  wayland_sources,
  include_directories : s9wm_inc,
  dependencies : [
    libm,
    libdrm,
    xcb,
    xlibs,
    xcb_randr,
    libscenefx_dep,
    wayland_server_dep,
    wlroots_dep,
    xkbcommon_dep,
    libinput_dep,
    libwayland_client_dep,
    pcre2_dep,
    pixman_dep,
    cjson_dep,
    pangocairo_dep,
    sdbus_dep,
  ],
  install : true,
  c_args : c_args,
  link_args : link_args,
)

# build s9msg

wayland_scanner_client_header = generator(
  wayland_scanner,
  output: '@BASENAME@-protocol.h',
  arguments: ['client-header', '@INPUT@', '@OUTPUT@']
)

wayland_scanner_private_code = generator(
  wayland_scanner,
  output: '@BASENAME@-protocol.c',
  arguments: ['private-code', '@INPUT@', '@OUTPUT@']
)

# use generator in s9msg target
s9msg_exe = executable('s9msg',
  's9msg/s9msg.c',
  'src/config/error_store.c',
  'src/common/log.c',
  'src/common/util.c',

  wayland_sources,

  include_directories : s9wm_inc,

  dependencies: [
    libwayland_client_dep,
    wlroots_dep,
    pcre2_dep,
  ],

  install: true,

  c_args: [
    '-g',
    '-O2',
    '-U_FORTIFY_SOURCE',
    '-Wno-unused-function',
    '-Wno-unused-parameter',
    '-DWLR_USE_UNSTABLE',
    '-D_POSIX_C_SOURCE=200809L',
  ],
)

# build s9nag (layer-shell nag/notification client)

s9nag_proto_h = custom_target('s9nag-layer-shell-client-proto',
  input : 'protocols/wlr-layer-shell-unstable-v1.xml',
  output : 'wlr-layer-shell-unstable-v1-client-protocol.h',
  command : [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)

s9nag_proto_c = custom_target('s9nag-layer-shell-private-code',
  input : 'protocols/wlr-layer-shell-unstable-v1.xml',
  output : 'wlr-layer-shell-unstable-v1-protocol.c',
  command : [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

s9nag_xdg_proto_h = custom_target('s9nag-xdg-shell-client-proto',
  input : wl_protocol_dir + '/stable/xdg-shell/xdg-shell.xml',
  output : 'xdg-shell-client-protocol.h',
  command : [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)

s9nag_xdg_proto_c = custom_target('s9nag-xdg-shell-private-code',
  input : wl_protocol_dir + '/stable/xdg-shell/xdg-shell.xml',
  output : 'xdg-shell-protocol.c',
  command : [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)

executable('s9nag',
  's9nag/s9nag.c',
  s9nag_proto_h,
  s9nag_proto_c,
  s9nag_xdg_proto_h,
  s9nag_xdg_proto_c,

  include_directories : s9wm_inc,

  dependencies: [
    libwayland_client_dep,
    pangocairo_dep,
  ],

  install: true,

  c_args: [
    '-g',
    '-O2',
    '-U_FORTIFY_SOURCE',
    '-Wno-unused-function',
    '-Wno-unused-parameter',
    '-DWLR_USE_UNSTABLE',
    '-D_POSIX_C_SOURCE=200809L',
  ],
)

mandir = get_option('mandir')
desktop_install_dir = join_paths(prefix, 'share/wayland-sessions')
portal_install_dir = join_paths(prefix, 'share/xdg-desktop-portal')
install_data('assets/s9wm.desktop', install_dir : desktop_install_dir)
install_data('assets/s9wm-session', install_dir : get_option('bindir'), install_mode : 'rwxr-xr-x')
install_data('assets/s9wm-portals.conf', install_dir : portal_install_dir)
install_data('assets/config.conf', install_dir : join_paths(sysconfdir, 's9wm'))
install_data('assets/config.toml', install_dir : join_paths(sysconfdir, 's9wm'))

# Ship s9wm-session.target so that systemd user services declaring
# WantedBy=graphical-session.target (portals, panels, ...) are started together
# with the session. s9wm activates the target itself, see
# set_activation_env() in src/main.c
install_data('assets/s9wm-session.target',
  install_dir : join_paths(prefix, 'lib/systemd/user'))

# generate the s9msg man page at build time so the version always
# matches the project version
s9msg_man_conf = configuration_data()
s9msg_man_conf.set('VERSION', meson.project_version())
install_data(
  configure_file(
    input : 's9msg/s9msg.1.in',
    output : 's9msg.1',
    configuration : s9msg_man_conf,
  ),
  install_dir : join_paths(mandir, 'man1'),
)

# generate the s9nag man page at build time so the version always
# matches the project version
s9nag_man_conf = configuration_data()
s9nag_man_conf.set('VERSION', meson.project_version())
install_data(
  configure_file(
    input : 's9nag/s9nag.1.in',
    output : 's9nag.1',
    configuration : s9nag_man_conf,
  ),
  install_dir : join_paths(mandir, 'man1'),
)

# tests: a headless smoke run (meson test). The test locker is a tiny ext-session-lock client
locker_proto_h = custom_target('test-locker-client-proto',
  input : wl_protocol_dir + '/staging/ext-session-lock/ext-session-lock-v1.xml',
  output : 'ext-session-lock-v1-client-protocol.h',
  command : [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
)
locker_proto_c = custom_target('test-locker-private-code',
  input : wl_protocol_dir + '/staging/ext-session-lock/ext-session-lock-v1.xml',
  output : 'ext-session-lock-v1-protocol.c',
  command : [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
)
s9_test_locker = executable('s9-test-locker',
  'tests/locker.c', locker_proto_h, locker_proto_c,
  dependencies : [libwayland_client_dep],
  install : false,
)
test('smoke', find_program('tests/smoke.sh'),
  args : [s9wm_exe, s9msg_exe, s9_test_locker, meson.current_source_dir()],
  timeout : 120,
  is_parallel : false,
)
