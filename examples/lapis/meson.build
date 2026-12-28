project('flua-lapis', meson_version: '>=1.10.0', subproject_dir: 'vendor')

root = meson.project_source_root()
flua = find_program(get_option('flua'))
python = import('python').find_installation('python3')
target = get_option('target')

lapis = subproject('lapis').get_variable('source_dir') / 'lapis'
colors = subproject('ansicolors').get_variable('source_dir')
date = subproject('date').get_variable('source_dir')
lpeg = subproject('lpeg').get_variable('source_dir')
cjson = subproject('cjson').get_variable('source_dir')
socket = subproject('luasocket').get_variable('source_dir') / 'src'
bear = subproject('bearssl').get_variable('source_dir')
sqlite = subproject('lsqlite3').get_variable('source_dir')

modules = {
  'ansicolors': colors / 'ansicolors.lua',
  'app': root / 'app.lua',
  'config': root / 'config.lua',
  'date': date / 'src/date.lua',
  'http.server': root / 'loopback.lua',
}
foreach name : [
  'application.route_group', 'application', 'config', 'coroutine', 'environment',
  'html', 'logging', 'nginx.context', 'request', 'router', 'session', 'spec',
  'util.encoding', 'util.fenv', 'util.functions', 'util', 'version', 'views.error', 'views.layout',
]
  modules += {'lapis.' + name: lapis / (name.replace('.', '/') + '.lua')}
endforeach
modules += {
  'lapis': lapis / 'init.lua',
  'ltn12': socket / 'ltn12.lua',
  'mime': socket / 'mime.lua',
  'request': root / 'request.lua',
  'socket.url': socket / 'url.lua',
  'socket': socket / 'socket.lua',
}

extensions = {
  'http.loop': root / 'http.c',
  'lpeg': lpeg / 'lptree.c',
  'cjson': cjson / 'lua_cjson.c',
  'socket.core': socket / 'luasocket.c',
  'mime.core': socket / 'mime.c',
  'openssl.hmac': root / 'hmac.c',
  'lsqlite3': sqlite / 'lsqlite3.c',
}
sources = []
foreach file : ['lpcap', 'lpcode', 'lpcset', 'lpprint', 'lpvm']
  sources += lpeg / (file + '.c')
endforeach
sources += [cjson / 'strbuf.c', cjson / 'fpconv.c', root / 'net.c']
foreach file : ['auxiliar', 'buffer', 'compat', 'except', 'inet', 'io', 'options',
                'select', 'tcp', 'timeout', 'udp']
  sources += socket / (file + '.c')
endforeach
foreach file : ['mac/hmac', 'hash/sha1', 'hash/sha2small', 'codec/dec32be', 'codec/enc32be']
  sources += bear / 'src' / (file + '.c')
endforeach
sources += sqlite / 'sqlite3.c'

args = ['-O3', '--aot-only', '--bundle-loads', '--target=' + target,
        '-DSQLITE_WITHOUT_ZONEMALLOC=1', '-DSQLITE_THREADSAFE=0',
        '-DSQLITE_TEMP_STORE=3', '-DSQLITE_DEFAULT_MEMSTATUS=0']
deps = sources + [socket / 'usocket.c']
foreach name, path : modules
  args += ['--module', name + '=' + path]
  deps += path
endforeach
foreach name, path : extensions
  args += ['--c-module', name + '=' + path]
  deps += path
endforeach
foreach dir : [lpeg, cjson, socket, bear / 'inc', bear / 'src', sqlite]
  args += ['--c-include', dir]
endforeach
foreach path : sources
  args += ['--c-source', path]
endforeach

server = custom_target('server', input: 'server.lua', output: 'server',
  command: [flua, args, '@INPUT@', '-o', '@OUTPUT@'],
  depend_files: deps, build_by_default: true)

if target == 'native'
  test('http', python, args: [files('verify.py'), server], timeout: 30)
  if find_program('oha', required: false).found()
    benchmark('keep-alive', python, args: [files('benchmark.py'), server], timeout: 90)
  endif
endif
