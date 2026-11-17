project('ideapad-83gh-posture', 'c',
  version: '0.1',
  license: 'GPL-3.0-or-later',
  default_options: ['c_std=gnu11', 'warning_level=2', 'werror=true'])

# GLib callbacks have fixed signatures.
add_project_arguments('-Wno-unused-parameter', language: 'c')

add_project_arguments('-DG_LOG_DOMAIN="ideapad-83gh-posture"', language: 'c')

glib = dependency('glib-2.0')
gio = dependency('gio-2.0')
qmi = dependency('qmi-glib')
qrtr = dependency('qrtr-glib')
m = meson.get_compiler('c').find_library('m')

core = static_library('core', 'src/proto.c', 'src/posture.c', dependencies: [glib, m])
core_dep = declare_dependency(link_with: core, include_directories: 'src', dependencies: [glib, m])

executable('ideapad-83gh-posture', 'src/main.c',
  dependencies: [core_dep, gio, qmi, qrtr],
  install: true)

foreach t : ['proto', 'posture']
  test(t, executable('test-' + t, 'tests/test-' + t + '.c', dependencies: core_dep))
endforeach
