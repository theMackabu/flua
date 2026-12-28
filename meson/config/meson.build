native = run_command(python, files('../../tools/flua_targets.py'), check: true).stdout().strip()
machine = get_option('compiler_host')
if machine == 'native'
  machine = native
endif

defines = {}
hosts = []
catalog = ''
foreach line : fs.read('../../tools/targets.txt').strip().split('\n')
  fields = line.split()
  if fields.length() == 0 or fields[0].startswith('#')
    continue
  endif
  catalog += '    {"' + fields[0] + '", "' + fields[4] + '"},\n'
  defines += {fields[0]: ['-DFTL_ARCH_' + fields[1], '-DFTL_OS_' + fields[2]]}
  if fields[3] != '-'
    hosts += fields[0]
  endif
endforeach
assert(machine in hosts, 'Unsupported compiler host. Choose ' + ', '.join(hosts))
requested = get_option('targets')
if requested == ['all']
  requested = defines.keys()
endif
targets = []
foreach name : requested
  target = name == 'native' ? machine : name
  assert(target in defines, 'Unknown backend ' + target + '. Choose ' + ', '.join(defines.keys()))
  if target not in targets
    targets += target
  endif
endforeach
assert(targets.length() > 0, 'Select at least one backend with -Dtargets=')

git = find_program('git')
keyval = import('keyval')
source_override = get_option('ftlc_source')
ftlc = root / (source_override == '' ? 'vendor/ftlc' : source_override)
src = ftlc / 'src'
if ftlc == root / 'vendor/ftlc'
  dep = subproject('ftlc')
  unity_src = dep.get_variable('unity')
  embed_src = dep.get_variable('mkembed')
  image_src = dep.get_variable('mkimage')
else
  assert(fs.exists(src / 'unity.cpp'), 'Missing FTLC sources in ' + src)
  unity_src = src / 'unity.cpp'
  embed_src = src / 'tools/mkembed.cpp'
  image_src = src / 'tools/mkimage.cpp'
endif
if source_override == ''
  assert(run_command(git, '-C', ftlc, 'rev-parse', 'HEAD', check: true).stdout().strip() ==
         keyval.load('vendor/ftlc.wrap')['revision'],
         'Update vendor/ftlc to the revision in vendor/ftlc.wrap or set -Dftlc_source')
endif
revision = run_command(git, '-C', ftlc, 'rev-parse', '--short', 'HEAD', check: true).stdout().strip()

lua = root / 'vendor/lua'
if fs.exists(lua / 'onelua.c') and not fs.exists(lua / 'meson.build')
  error('Migrate the existing Lua checkout with meson subprojects packagefiles --apply lua')
endif
lua_dep = subproject('lua')
assert(run_command(git, '-C', lua, 'rev-parse', 'HEAD', check: true).stdout().strip() ==
       keyval.load('vendor/lua.wrap')['revision'], 'Expected Lua 5.5.1 in vendor/lua')

foreach repo : [ftlc, lua]
  git_path = ['-C', repo, 'rev-parse', '--path-format=absolute', '--git-path']
  head = fs.read(run_command(git, git_path, 'HEAD', check: true).stdout().strip()).strip()
  if head.startswith('ref: ')
    ref = run_command(git, git_path, head.substring(5), check: true).stdout().strip()
    if fs.is_file(ref)
      fs.read(ref)
    endif
  endif
endforeach

seed_path = get_option('ftlc_seed')
if not get_option('bootstrap')
  if seed_path != ''
    seed = find_program(seed_path.contains('/') ? root / seed_path : seed_path)
  else
    seed = find_program(root / '../bin/ftlc', 'ftlc', required: false)
  endif
endif
bootstrap = get_option('bootstrap') or not seed.found()
if bootstrap
  add_languages('cpp', native: true, required: true)
  cxx = meson.get_compiler('cpp', native: true).cmd_array()
endif
