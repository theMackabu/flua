project('flua', version: '0.3-dev', meson_version: '>=1.10.0', subproject_dir: 'vendor')

root = meson.project_source_root()
out = meson.project_build_root()
fs = import('fs')
python = import('python').find_installation('python3')
helper = [python, files('tools/build_support.py')]
subdir('meson/config')
subdir('meson/ftlc')

bindir = get_option('bindir')
share = get_option('datadir') / 'flua'
primary = machine in targets ? machine : targets[0]
configure_file(input: 'meson/cli.h.in', output: 'flua-config.h', configuration: {
  'HOST': machine, 'PRIMARY': primary, 'REVISION': revision,
  'VERSION': meson.project_version(), 'LUA': '5.5.1', 'CATALOG': catalog,
})
foreach name, value : {
  'host': machine, 'revision': revision, 'targets': ' '.join(targets),
  'ftlc-source': ftlc, 'ftlc-seed': seed.full_path(),
}
  configure_file(input: 'meson/value.in', output: name, configuration: {'VALUE': value})
endforeach

configure_file(input: unity_src, output: 'ftlc-unity.inc',
  command: [helper, 'backend', '@INPUT@', '@OUTPUT@'])
runtime_gen = [python, files('tools/runtime.py')]
runtime_deps = files('runtime/aot.c', 'runtime/sort.c', 'runtime/pattern.c', 'tools/build_support.py')
runtime = custom_target('lua-runtime', output: ['lua-runtime.c', 'library-fields.inc'],
  command: [runtime_gen, '@OUTPUT0@', '@DEPFILE@'], depfile: 'lua-runtime.d',
  depend_files: runtime_deps)
variants = ['flua']
if get_option('internal')
  internal = custom_target('lua-internal', output: ['lua-internal.c', 'lua-internal-host.c'],
    command: [runtime_gen, '--internal', '@OUTPUT0@', '@DEPFILE@'],
    depfile: 'lua-internal.d', depend_files: runtime_deps)
  variants += 'flua-internal'
endif

json = subproject('yyjson')
configure_file(input: json.get_variable('license_file'), output: 'YYJSON-LICENSE', copy: true)
configure_file(input: 'meson/value.in', output: 'yyjson-source',
               configuration: {'VALUE': json.get_variable('headers')})
driver_args = common + ['-I' + json.get_variable('headers'),
                        '-DYYJSON_DISABLE_WRITER=1', '-DYYJSON_DISABLE_UTILS=1',
                        '-DYYJSON_DISABLE_FAST_FP_CONV=1', '-DYYJSON_DISABLE_NON_STANDARD=1']
if machine == 'x64-linux'
  driver_args += '-march=x86-64'
endif
drivers = []
compilers = {}
foreach t : targets
  foreach variant : variants
    extra = []
    deps = [runtime, images[t]]
    if variant == 'flua-internal'
      extra += '-DFLUA_INTERNAL_TESTS=1'
      deps += internal
    endif
    binary = t == primary ? variant : variant + '-' + t
    driver = custom_target(binary, output: binary,
      input: ['src/unity.cpp', 'src/frontend/unity.c', json.get_variable('source')],
      command: [compiler, driver_args, extra, backend_args[t], '-I' + out,
                '-I' + root / 'include', '-I' + lua, compile_args],
      depends: deps, depfile: variant + '-' + t + '.d', env: build_env,
      build_by_default: true, install: variant == 'flua',
      install_dir: bindir, install_tag: t, install_mode: 'rwxr-xr-x')
    drivers += driver
    if variant == 'flua'
      compilers += {t: driver}
    endif
  endforeach
endforeach

install_data(json.get_variable('license_file'), rename: 'YYJSON-LICENSE', install_dir: share, install_tag: 'flua')
install_data('LICENSE.txt', install_dir: share, install_tag: 'flua')
install_subdir('vendor/license', strip_directory: true, install_dir: share, install_tag: 'flua')

if machine == native
  if native in targets
    reference = custom_target('lua55', input: lua_dep.get_variable('onelua'), output: 'lua55',
      command: [seed, host_args, '-DLUA_USE_JUMPTABLE=0', compile_args],
      depfile: 'lua55.d', env: build_env, build_by_default: false)
  endif
  subdir('tests')
endif

summary({'Compiler host': machine, 'Backends': targets, 'FTLC': ftlc + ' (' + revision + ')',
         'Bootstrap': bootstrap, 'Internal test drivers': get_option('internal')}, section: 'FLua')
