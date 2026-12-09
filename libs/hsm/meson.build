#
# The MIT License (MIT)
#
# Copyright (c) Adel Mamin
#
# Source: https://github.com/adel-mamin/amast
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

hsm_src = [files('hsm.c')]

hsm_inc = include_directories(
    'tests' / 'submachine' / 'complex',
    'tests' / 'submachine' / 'calc',
    'tests' / 'regular',
    'tests',
)

libhsm = library(
    'hsm',
    [hsm_src],
    c_args: ['-fno-sanitize=all', '-Os', '-fno-trapv'],
    include_directories: [inc, hsm_inc],
)

libhsm_dep = declare_dependency(
    sources: [hsm_src],
    include_directories: [inc, hsm_inc],
)

libhsm_test_dep = declare_dependency(
    sources: [
        files(
            'tests' / 'regular' / 'regular.c',
            'tests' / 'submachine' / 'calc' / 'calc.c',
            'tests' / 'submachine' / 'complex' / 'submachine.c',
        ),
    ],
)

libraries += libhsm

if unit_test
    foreach name : [
        'hsm_top_as_nca',
        'deep_state',
        'redispatch',
        'dtor',
        'history',
        'reenter',
        'event_queue',
        'defer',
    ]
        e = executable(
            name,
            ['tests' / (name + '.c')],
            dependencies: [
                libhsm_dep,
                libhsm_test_dep,
                libstr_dep,
                libassert_dep,
                libevent_dep,
            ],
            include_directories: [include_directories('tests')],
        )
        test(name, e, suite: 'hsm')
    endforeach

    e = executable(
        'regular',
        ['tests' / 'regular' / 'test.c'],
        dependencies: [libhsm_dep, libhsm_test_dep, libstr_dep, libassert_dep],
        include_directories: [include_directories('tests')],
    )
    test('regular', e, suite: 'hsm')

    e = executable(
        'submachine-basic',
        ['tests' / 'submachine' / 'basic' / 'test.c'],
        dependencies: [libhsm_dep, libhsm_test_dep, libstr_dep, libassert_dep],
        include_directories: [include_directories('tests')],
    )
    test('submachine-basic', e, suite: 'hsm')

    e = executable(
        'submachine-complex',
        ['tests' / 'submachine' / 'complex' / 'test.c'],
        dependencies: [libhsm_dep, libhsm_test_dep, libstr_dep, libassert_dep],
        include_directories: [include_directories('tests')],
    )
    test('submachine-complex', e, suite: 'hsm')

    e = executable(
        'submachine-calc',
        ['tests' / 'submachine' / 'calc' / 'test.c'],
        dependencies: [
            libhsm_dep,
            libhsm_test_dep,
            libstr_dep,
            libm_dep,
            libassert_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('submachine-calc', e, suite: 'hsm')
endif
