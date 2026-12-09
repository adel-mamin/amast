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

ao_src = [files('ao.c')]

ao_src_cooperative = [files('cooperative' / 'port.c')]
ao_src_preemptive = [files('preemptive' / 'port.c')]

libao_cooperative = library(
    'ao_cooperative',
    [ao_src, ao_src_cooperative],
    c_args: ['-Os', '-fno-trapv'],
    include_directories: [inc, '.'],
)

libao_preemptive = library(
    'ao_preemptive',
    [ao_src, ao_src_preemptive],
    c_args: ['-Os', '-fno-trapv'],
    include_directories: [inc, '.'],
)

libao_cooperative_dep = declare_dependency(
    sources: [ao_src, ao_src_cooperative],
    dependencies: [libevent_dep, libtimer_dep, libbit_dep],
    include_directories: [inc, '.'],
)

libao_preemptive_dep = declare_dependency(
    sources: [ao_src, ao_src_preemptive],
    dependencies: [libevent_dep, libtimer_dep, libbit_dep],
    include_directories: [inc, '.'],
)

libraries += libao_cooperative
libraries += libao_preemptive

if pal_backend != 'stubs'
    e = executable(
        'minimal_preemptive',
        ['tests' / 'minimal.c'],
        c_args: ['-DAM_TEST_PREEMPTIVE'],
        dependencies: [
            libao_preemptive_dep,
            libpal_dep,
            libassert_dep,
            libevent_dep,
            libhsm_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('minimal_preemptive', e, suite: 'ao')

    e = executable(
        'minimal_cooperative',
        ['tests' / 'minimal.c'],
        dependencies: [
            libao_cooperative_dep,
            libpal_dep,
            libassert_dep,
            libbit_dep,
            libevent_dep,
            libhsm_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('minimal_cooperative', e, suite: 'ao')

    e = executable(
        'priority_cooperative',
        ['tests' / 'priority.c'],
        c_args: ['-DAM_AO_NUM_MAX=2', '-DAM_EVT_HANDLERS_NUM_MAX=2'],
        dependencies: [libao_cooperative_dep, libpal_dep],
    )
    test('priority_cooperative', e, suite: 'ao')
    test('priority_duplicate_cooperative', e, args: ['--duplicate'], suite: 'ao')
    test('priority_exhausted_cooperative', e, args: ['--exhausted'], suite: 'ao')

    e = executable(
        'priority_fresh_id_cooperative',
        ['tests' / 'priority.c'],
        c_args: ['-DAM_AO_NUM_MAX=3', '-DAM_EVT_HANDLERS_NUM_MAX=3'],
        dependencies: [libao_cooperative_dep, libpal_dep],
    )
    test('priority_fresh_id_cooperative', e, suite: 'ao')

    if pal_backend == 'posix' or pal_backend == 'libuv'
        e = executable(
            'capacity_cooperative',
            [
                'tests' / 'capacity.c',
                pal_src,
                '..' / 'pal' / pal_backend / 'assert.c',
            ],
            c_args: [
                '-DAM_AO_NUM_MAX=4',
                '-DAM_EVT_HANDLERS_NUM_MAX=4',
                '-DAM_TASK_NUM_MAX=2',
                '-DAM_ASSERT_FAILURE_ENABLED=1',
                pal_backend == 'libuv' ? ['-std=gnu11'] : [],
            ],
            dependencies: [libao_cooperative_dep, libpal_ext_dep],
            include_directories: inc,
        )
        test('capacity_cooperative', e, suite: 'ao')
    endif

    e = executable(
        'priority_preemptive',
        ['tests' / 'minimal.c'],
        c_args: [
            '-DAM_TEST_PREEMPTIVE',
            '-DAM_AO_NUM_MAX=2',
            '-DAM_EVT_HANDLERS_NUM_MAX=2',
        ],
        dependencies: [
            libao_preemptive_dep,
            libpal_dep,
            libassert_dep,
            libhsm_dep,
        ],
    )
    test('priority_preemptive', e, suite: 'ao')

    e = executable(
        'publish_cooperative',
        ['tests' / 'publish.c'],
        dependencies: [
            libao_cooperative_dep,
            libpal_dep,
            libassert_dep,
            libbit_dep,
            libstr_dep,
            libhsm_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('publish_cooperative', e, suite: 'ao')

    e = executable(
        'stop_preemptive',
        ['tests' / 'stop.c'],
        dependencies: [
            libao_preemptive_dep,
            libpal_dep,
            libassert_dep,
            libbit_dep,
            libhsm_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('stop_preemptive', e, suite: 'ao')

    e = executable(
        'stop_cooperative',
        ['tests' / 'stop.c'],
        dependencies: [
            libao_cooperative_dep,
            libpal_dep,
            libassert_dep,
            libbit_dep,
            libevent_dep,
            libhsm_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('stop_cooperative', e, suite: 'ao')

    e = executable(
        'publish_shared_preemptive',
        ['tests' / 'publish_shared.c', 'tests' / 'regression.c'],
        dependencies: [
            libao_preemptive_dep,
            libpal_dep,
            libassert_dep,
        ],
        include_directories: [include_directories('tests')],
    )
    test('publish_shared_preemptive', e, suite: 'ao')

    foreach mode : ['cooperative', 'preemptive']
        ao_dep = mode == 'cooperative' ? libao_cooperative_dep : libao_preemptive_dep
        foreach name : [
            'timer',
            'empty',
            'init_stop',
            'crash_dump',
            'timer_race',
        ]
            e = executable(
                name + '_' + mode,
                ['tests' / (name + '.c'), 'tests' / 'regression.c'],
                c_args: [
                    (name == 'init_stop' and mode == 'preemptive') ? [
                        '-DAM_TEST_PREEMPTIVE',
                    ] : [],
                ],
                dependencies: [ao_dep, libpal_dep, libassert_dep],
                include_directories: [include_directories('tests')],
            )
            test(name + '_' + mode, e, suite: 'ao')
        endforeach
        # Provide our own assertion hook for the optional negative test.
        e = executable(
            'timer_cfg_' + mode,
            ['tests' / 'timer_cfg.c', 'tests' / 'regression.c'],
            dependencies: [ao_dep, libpal_dep],
            include_directories: [include_directories('tests')],
        )
        test('timer_cfg_' + mode, e, suite: 'ao')
        test('timer_cfg_invalid_' + mode, e, args: ['--invalid'], suite: 'ao')
    endforeach
endif
