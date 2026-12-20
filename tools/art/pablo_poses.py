"""Poses of Pablo in every animation.

Most animations are keyframes: poses at chosen times with smooth motion between them. A keyframe
names only the values that change; the others stay as in the keyframe before it.
"""

from __future__ import annotations

from math import cos, pi, sin

import numpy as np
from scipy.interpolate import PchipInterpolator

from pablo_puppet import REST, Pose

Keyframes = list[tuple[float, Pose]]

SWITCHES = ("hammer_in_front", "two_hands", "hurt")  # change at once

# Running, with the hammer on the shoulder
RUN = dict(
    hip_x=0, hip_y=-21, neck_x=3, neck_y=-48, head_x=1.5, head_y=-17, grip_x=25, grip_y=-40,
    hammer_angle=-152, hammer_reach=63, hammer_in_front=0, cloak_top_angle=118, cloak_hem_angle=136,
    cloak_length=36, cloak_width=15, flap_length=0.95, flap_angle=88, back_foot_x=-14,
    front_foot_x=12,
)

# The hammer on its way from the ground to the shoulder
LIFT: Keyframes = [
    (0, dict(grip_x=34, grip_y=-41, hammer_angle=91, hammer_reach=29, hammer_in_front=1)),
    (0.3, dict(grip_x=32, grip_y=-46, hammer_angle=40, hammer_reach=36)),
    (0.6, dict(grip_x=27, grip_y=-50, hammer_angle=-62, hammer_reach=45)),
    (0.82, dict(grip_x=25, grip_y=-46, hammer_angle=-125, hammer_reach=56, hammer_in_front=0)),
    (1, dict(grip_x=25, grip_y=-40, hammer_angle=-152, hammer_reach=63)),
]

# In the air the time is the vertical speed: 0 leaving the ground, 0.6 the top, 1 falling fast
AIR: Keyframes = [
    (
        0,
        {
            **RUN,
            **dict(
                hip_x=1, hip_y=-21, neck_x=6, neck_y=-49, head_angle=-4, back_foot_x=-13,
                back_foot_y=1, back_toe_angle=75, front_foot_x=3, front_foot_y=-2,
                front_toe_angle=60, cloak_top_angle=112, cloak_hem_angle=102, cloak_length=38,
                cloak_width=12.5, flutter=0.06, hammer_angle=-150, grip_y=-41, flap_angle=95,
                head_y=-18,
            ),
        },
    ),
    (
        0.2,
        dict(
            neck_x=7, neck_y=-49.5, head_angle=-5, back_foot_x=-12, back_foot_y=-2,
            back_toe_angle=80, front_foot_x=9, front_foot_y=-9, front_toe_angle=55,
            cloak_top_angle=114, cloak_hem_angle=104, cloak_length=38.5,
        ),
    ),
    (
        0.42,
        dict(
            neck_x=5, neck_y=-49, head_angle=-1, back_foot_x=-9, back_foot_y=-6, back_toe_angle=70,
            front_foot_x=12, front_foot_y=-13, front_toe_angle=40, cloak_top_angle=120,
            cloak_hem_angle=122, cloak_width=14, hammer_angle=-153,
        ),
    ),
    (
        0.6,
        dict(
            neck_x=3, neck_y=-47.5, hip_y=-21, head_angle=3, back_foot_x=-7, back_foot_y=-9,
            back_toe_angle=55, front_foot_x=11, front_foot_y=-13, front_toe_angle=30,
            cloak_top_angle=130, cloak_hem_angle=152, cloak_width=15.5, hammer_angle=-150,
            grip_y=-42, head_y=-17.5,
        ),
    ),
    (
        0.78,
        dict(
            neck_x=3, head_angle=6, back_foot_x=-4, back_foot_y=-6, back_toe_angle=60,
            front_foot_x=11, front_foot_y=-9, front_toe_angle=35, cloak_top_angle=146,
            cloak_hem_angle=178, cloak_width=16, hammer_angle=-143, grip_y=-43,
        ),
    ),
    (
        1,
        dict(
            neck_x=3, neck_y=-47, head_angle=9, back_foot_x=0, back_foot_y=-2, back_toe_angle=70,
            front_foot_x=11, front_foot_y=-7, front_toe_angle=45, cloak_top_angle=160,
            cloak_hem_angle=196, cloak_width=15, cloak_length=35, hammer_angle=-136, grip_y=-43,
            flap_angle=70,
        ),
    ),
]

DASH = dict(
    REST,
    hip_x=-2, hip_y=-19, neck_x=13, neck_y=-40, head_x=8, head_y=-14.5, head_angle=7, grip_x=30,
    grip_y=-35, hammer_angle=-6, hammer_reach=31, hammer_in_front=1, two_hands=0,
    cloak_top_angle=176, cloak_hem_angle=186, cloak_length=37, cloak_width=10.5, flutter=0.17,
    flap_length=0, back_foot_x=-24, back_foot_y=-2, back_toe_angle=50, front_foot_x=12,
    front_foot_y=-8, front_toe_angle=25,
)

# The blow lands at 0.40
SWING: Keyframes = [
    (0, REST),
    (
        0.09,
        dict(
            neck_x=-2, neck_y=-44, hip_y=-19, head_angle=-3, grip_x=22, grip_y=-44, hammer_angle=20,
            hammer_reach=40, cloak_top_angle=96, cloak_hem_angle=88, back_foot_x=-12,
            front_foot_x=9, two_hands=1,
        ),
    ),
    (
        0.18,
        dict(
            neck_x=-5, neck_y=-46, hip_x=-2, head_angle=-8, grip_x=6, grip_y=-66, hammer_angle=-100,
            hammer_reach=42, hammer_in_front=1, cloak_top_angle=92, cloak_hem_angle=80,
            back_foot_x=-13, front_foot_x=11,
        ),
    ),
    (
        0.27,
        dict(
            neck_x=-5.5, neck_y=-47.5, head_angle=-9, grip_x=1, grip_y=-72, hammer_angle=-172,
            hammer_reach=44, cloak_top_angle=90, cloak_hem_angle=78, head_y=-17,
        ),
    ),
    (
        0.315,
        dict(
            neck_x=-3, neck_y=-48, head_angle=-6, grip_x=9, grip_y=-74, hammer_angle=-150,
            hammer_reach=44, cloak_top_angle=98, cloak_hem_angle=90,
        ),
    ),
    (
        0.36,
        dict(
            neck_x=5, neck_y=-46, hip_x=1, head_angle=4, grip_x=27, grip_y=-57, hammer_angle=-60,
            hammer_reach=44, cloak_top_angle=125, cloak_hem_angle=125, back_foot_x=-18,
            front_foot_x=13,
        ),
    ),
    (
        0.40,
        dict(
            neck_x=11, neck_y=-40, hip_x=0, hip_y=-17, head_x=3, head_y=-15.5, head_angle=13,
            grip_x=27, grip_y=-26, hammer_angle=7, hammer_reach=40, head_squash=0.97,
            cloak_top_angle=158, cloak_hem_angle=178, flap_length=0, back_foot_x=-21,
            front_foot_x=14,
        ),
    ),
    (
        0.46,
        dict(
            neck_y=-39, head_angle=14, grip_y=-24.5, hammer_angle=6, head_squash=0.96,
            cloak_top_angle=150, cloak_hem_angle=166,
        ),
    ),
    (
        0.60,
        dict(
            neck_y=-40, head_angle=12, head_squash=1, cloak_top_angle=135, cloak_hem_angle=140,
            grip_y=-25.5, hammer_angle=7,
        ),
    ),
    (
        0.78,
        dict(
            neck_x=6, neck_y=-43, hip_y=-18.5, head_x=1, head_y=-17, head_angle=4, grip_x=30,
            grip_y=-33, hammer_angle=32, hammer_reach=34, cloak_top_angle=112, cloak_hem_angle=108,
            back_foot_x=-13, front_foot_x=9, flap_length=0.8, two_hands=0,
        ),
    ),
    (1, REST),
]

SWING_FROM_SHOULDER: Keyframes = [
    (0, {**RUN, **dict(back_foot_x=-11, front_foot_x=9)}),
    (
        0.1,
        dict(
            neck_x=-1, neck_y=-46, head_angle=-4, grip_x=15, grip_y=-54, hammer_angle=-158,
            hammer_reach=52, cloak_top_angle=108, cloak_hem_angle=112, back_foot_x=-12,
            front_foot_x=10,
        ),
    ),
    (
        0.18,
        dict(
            neck_x=-4, neck_y=-47, hip_x=-2, hip_y=-19, head_angle=-8, grip_x=5, grip_y=-68,
            hammer_angle=-166, hammer_reach=45, hammer_in_front=1, two_hands=1, cloak_top_angle=94,
            cloak_hem_angle=84, back_foot_x=-13, front_foot_x=11, head_x=0, head_y=-17,
            cloak_width=17.5, flap_length=1,
        ),
    ),
    *SWING[3:],
]

# Times of the frames of a swing, denser around the blow. "hold" of the attack animations in
# art/pablo/sprite.json gives every frame its share of the 0.72 s that a swing takes.
SWING_TIMES = [
    float(t)
    for part in ((0.03, 0.26, 6), (0.285, 0.40, 7), (0.425, 0.56, 5), (0.61, 0.97, 8))
    for t in np.linspace(*part)
]


def spaced(count: int, start: float, end: float) -> list[float]:
    return list(np.linspace(start, end, count))


def interpolate(keyframes: Keyframes, times: list[float]) -> list[Pose]:
    full = []
    pose = dict(REST)
    for _, changes in keyframes:
        pose = {**pose, **changes}
        full.append(pose)
    key_times = [t for t, _ in keyframes]
    poses = [{} for _ in times]
    for name in REST:
        values = [pose[name] for pose in full]
        if name in SWITCHES:
            indices = np.searchsorted(key_times, np.array(times) + 1e-9, "right") - 1
            result = [values[max(0, i)] for i in indices]
        else:
            result = PchipInterpolator(key_times, values)(times)
        for pose, value in zip(poses, result):
            pose[name] = float(value)
    return poses


def flutter(poses: list[Pose], rate: float, strength: float | None = None) -> list[Pose]:
    """Makes the cloak wave by `rate` of a cycle every frame."""
    for i, pose in enumerate(poses):
        pose["flutter_phase"] = i * rate
        if strength is not None:
            pose["flutter"] = strength
    return poses


def with_hammer(poses: list[Pose], times: list[float]) -> list[Pose]:
    """Takes the hammer and the grip from LIFT at the given times."""
    for pose, lift in zip(poses, interpolate(LIFT, times)):
        pose.update({name: lift[name] for name in LIFT[0][1]})
    return poses


def idle() -> list[Pose]:
    poses = []
    for i in range(24):
        t = 2 * pi * i / 24
        breath, lag = sin(t), sin(t - 0.8)
        poses.append(
            dict(
                REST,
                neck_y=-47 + 0.9 * breath, head_y=-17.5 + 0.5 * lag, head_angle=0.6 * lag,
                hip_y=-21 + 0.3 * breath, cloak_top_angle=104 + 0.8 * lag,
                cloak_hem_angle=101 + 3 * lag, flutter_phase=i / 24, flutter=0.035,
                cloak_width=17.5 + 0.4 * breath,
            )
        )
    return poses


def _running_foot(phase: float) -> tuple[float, float, float]:
    """Position and toe angle: on the ground for 0.45 of the cycle, then swinging forward."""
    phase %= 1
    if phase < 0.45:
        return 14 - 29 * phase / 0.45, 0, 0
    t = (phase - 0.45) / 0.55
    x = -15 + 29 * t * t * (3 - 2 * t)
    y = -10.5 * sin(pi * t) ** 0.9 * (1 - 0.25 * t)
    return x, y, 70 * sin(pi * min(1, t * 1.15)) * (1 - t)


def running(phase: float) -> Pose:
    bob = -1.7 * abs(sin(2 * pi * phase + 0.35)) + 0.8
    sway = sin(4 * pi * phase - 0.4)
    front, back = _running_foot(phase), _running_foot(phase + 0.5)
    return dict(
        REST,
        **{
            **RUN,
            **dict(
                hip_y=-21 + bob, neck_y=-48 + bob, head_y=-17 + 0.6 * sway, head_angle=1.2 + sway,
                hammer_angle=-152 + 1.6 * sway, grip_y=-40 + bob * 1.1, front_foot_x=front[0] + 1,
                front_foot_y=front[1], front_toe_angle=front[2], back_foot_x=back[0] - 1,
                back_foot_y=back[1], back_toe_angle=back[2], cloak_top_angle=119 + 3 * sway,
                cloak_hem_angle=140 + 9 * sin(4 * pi * phase - 1.3), flutter_phase=2 * phase,
                flutter=0.10, flap_angle=92 + 6 * sway,
            ),
        },
    )


def run() -> list[Pose]:
    return [running(i / 20) for i in range(20)]


def run_start() -> list[Pose]:
    count = 8
    poses = []
    for i in range(count):
        weight = (i + 1) / (count + 1)
        target = running(0.55 + 0.4 * weight)
        poses.append({k: REST[k] * (1 - weight) + target[k] * weight for k in REST})
    return with_hammer(poses, spaced(count, 0.1, 0.94))


def run_stop() -> list[Pose]:
    poses = interpolate(
        [
            (0, {**RUN, **dict(back_foot_x=-13, front_foot_x=12)}),
            (
                0.3,
                dict(
                    hip_x=-2, neck_x=-2, neck_y=-45, hip_y=-19, head_angle=-5, cloak_top_angle=100,
                    cloak_hem_angle=82, head_x=0, back_foot_x=-11, front_foot_x=12,
                ),
            ),
            (
                0.65,
                dict(
                    hip_x=0, neck_x=1.5, neck_y=-45.5, hip_y=-20, head_angle=3, cloak_top_angle=106,
                    cloak_hem_angle=112, back_foot_x=-8, front_foot_x=6,
                ),
            ),
            (1, REST),
        ],
        spaced(12, 0.06, 0.95),
    )
    return with_hammer(poses, [1 - t for t in spaced(12, 0.06, 0.97)])


def jump_start() -> list[Pose]:
    poses = interpolate(
        [
            (0, REST),
            (
                0.3,
                dict(
                    hip_y=-16, neck_y=-40, neck_x=2, head_angle=5, head_y=-16.5, head_squash=0.95,
                    cloak_top_angle=112, cloak_hem_angle=120,
                ),
            ),
            (0.65, dict(interpolate(AIR, [0])[0], head_squash=1.03)),
            (1, interpolate(AIR, [0.16])[0]),
        ],
        spaced(6, 0.12, 0.95),
    )
    return with_hammer(poses, spaced(6, 0.15, 0.96))


def jump() -> list[Pose]:
    return flutter(interpolate(AIR, spaced(24, 0, 1)), 0.06, 0.09)


def fall() -> list[Pose]:
    pose = interpolate(AIR, [1])[0]
    poses = []
    for i in range(12):
        t = 2 * pi * i / 12
        poses.append(
            dict(
                pose,
                flutter_phase=23 * 0.06 + i / 12, flutter=0.16, cloak_hem_angle=196 + 5 * sin(t),
                head_angle=9 + 0.8 * sin(t), back_foot_y=-2 + 0.8 * sin(t),
                front_foot_y=-7 + 0.8 * cos(t), hammer_angle=-136 + 1.2 * sin(t),
            )
        )
    return poses


def air_ready() -> list[Pose]:
    poses = with_hammer(interpolate(AIR, spaced(7, 0.62, 0.8)), spaced(7, 0.08, 0.95))
    return flutter(poses, 0.06, 0.09)


def land() -> list[Pose]:
    times = spaced(18, 0, 0.97)
    poses = interpolate(
        [
            (
                0,
                dict(
                    interpolate(AIR, [1])[0],
                    back_foot_y=0, front_foot_y=0, back_toe_angle=0, front_toe_angle=0,
                    back_foot_x=-8, front_foot_x=10, hip_y=-18, neck_y=-43,
                ),
            ),
            (
                0.14,
                dict(
                    hip_y=-11, neck_y=-33, neck_x=5, head_angle=8, head_y=-15.5, head_squash=0.92,
                    back_foot_x=-14, front_foot_x=13, cloak_top_angle=135, cloak_hem_angle=150,
                    hammer_angle=-148, grip_x=26, grip_y=-28, cloak_length=34,
                ),
            ),
            (
                0.3,
                dict(
                    hip_y=-12, neck_y=-34.5, head_angle=5, head_squash=0.96, cloak_top_angle=112,
                    cloak_hem_angle=105, hammer_angle=-154, grip_y=-29,
                ),
            ),
            (
                0.55,
                dict(
                    hip_y=-17, neck_y=-42, neck_x=2, head_angle=0, head_y=-17, head_squash=1.01,
                    back_foot_x=-11, front_foot_x=9, cloak_top_angle=100, cloak_hem_angle=92,
                ),
            ),
            (
                0.8,
                dict(
                    hip_y=-21.5, neck_y=-48, neck_x=0, head_angle=-1.5, head_y=-18,
                    head_squash=1.01, cloak_top_angle=102, cloak_hem_angle=98, back_foot_x=-8,
                    front_foot_x=5,
                ),
            ),
            (1, {**REST, "hammer_in_front": 0}),
        ],
        times,
    )
    lowering = [(pose, t) for pose, t in zip(poses, times) if t > 0.36]
    with_hammer([pose for pose, _ in lowering], [1 - (t - 0.36) / 0.64 for _, t in lowering])
    for pose, _ in lowering:
        # The grip follows the body while he is still crouching
        pose["grip_y"] += max(0, -47 - pose["neck_y"]) * 0.5
    return flutter(poses, 0.06, 0.05)


def _dash_after(start: Keyframes, times: list[float]) -> list[Pose]:
    flight = []
    for i in range(7):
        wave = sin(2 * pi * i / 7)
        flight.append(
            dict(
                DASH,
                cloak_hem_angle=186 + 7 * wave, head_angle=7 + 0.6 * wave, front_foot_y=-8 + wave,
            )
        )
    stop = interpolate(
        [
            (0, DASH),
            (
                0.3,
                dict(
                    hip_x=-3, hip_y=-17, neck_x=2, neck_y=-42, head_x=1, head_y=-17, head_angle=-4,
                    back_foot_x=-9, back_foot_y=0, back_toe_angle=0, front_foot_x=16,
                    front_foot_y=0, front_toe_angle=0, cloak_top_angle=110, cloak_hem_angle=70,
                    cloak_width=14, hammer_angle=12, grip_x=27, grip_y=-32, hammer_reach=33,
                    flutter=0.08, flap_length=0.6,
                ),
            ),
            (
                0.65,
                dict(
                    hip_x=-1, hip_y=-19.5, neck_x=1, neck_y=-45.5, head_angle=2, back_foot_x=-8,
                    front_foot_x=9, cloak_top_angle=106, cloak_hem_angle=112, hammer_angle=55,
                    grip_x=33, grip_y=-39, hammer_reach=30, flap_length=1,
                ),
            ),
            (1, REST),
        ],
        spaced(10, 0.1, 0.96),
    )
    return flutter(interpolate(start, times) + flight + stop, 0.14)


def dash() -> list[Pose]:
    return _dash_after(
        [
            (0, REST),
            (
                0.4,
                dict(
                    hip_x=-2, hip_y=-17, neck_x=5, neck_y=-42.5, head_x=2, head_y=-16.5,
                    head_angle=4, grip_x=31, grip_y=-37, hammer_angle=45, hammer_reach=30,
                    cloak_top_angle=128, cloak_hem_angle=136, flap_length=0.5, back_foot_x=-15,
                    front_foot_x=9, front_foot_y=-3,
                ),
            ),
            (0.75, dict(DASH, hammer_angle=10)),
            (1, DASH),
        ],
        spaced(5, 0.15, 0.97),
    )


def dash_shoulder() -> list[Pose]:
    return _dash_after(
        [
            (0, {**RUN, **dict(neck_x=1, head_angle=-3, head_x=0)}),
            (
                0.25,
                dict(
                    hip_x=-2, hip_y=-17, neck_x=4, neck_y=-42, head_angle=2, grip_x=24, grip_y=-42,
                    hammer_angle=-95, hammer_reach=44, hammer_in_front=1, cloak_top_angle=140,
                    cloak_hem_angle=150, flap_length=0.5, back_foot_x=-17, front_foot_x=9,
                    front_foot_y=-4,
                ),
            ),
            (0.6, dict(DASH, hammer_angle=-25, hammer_reach=36)),
            (1, DASH),
        ],
        spaced(5, 0.12, 0.96),
    )


def attack() -> list[Pose]:
    return flutter(interpolate(SWING, SWING_TIMES), 0.05, 0.06)


def attack_shoulder() -> list[Pose]:
    return flutter(interpolate(SWING_FROM_SHOULDER, SWING_TIMES), 0.05, 0.06)


def hurt() -> list[Pose]:
    poses = interpolate(
        [
            (0, REST),
            (
                0.12,
                dict(
                    hurt=1, hip_x=-3, hip_y=-19, neck_x=-9, neck_y=-45, head_angle=-16, head_x=-3,
                    grip_x=19, grip_y=-34, hammer_angle=-45, hammer_reach=40, cloak_top_angle=78,
                    cloak_hem_angle=52, back_foot_x=-6, front_foot_x=11, front_foot_y=-4,
                    front_toe_angle=-20,
                ),
            ),
            (
                0.3,
                dict(
                    hip_x=-5, neck_x=-11, head_angle=-19, hammer_angle=-38, cloak_top_angle=70,
                    cloak_hem_angle=45, front_foot_y=-6,
                ),
            ),
            (
                0.5,
                dict(
                    neck_x=-8, neck_y=-44, head_angle=-11, hammer_angle=-10, cloak_top_angle=92,
                    cloak_hem_angle=95, front_foot_x=9, front_foot_y=0, front_toe_angle=0,
                    grip_x=24,
                ),
            ),
            (
                0.75,
                dict(
                    hurt=0, hip_x=-1, neck_x=-2, neck_y=-44, hip_y=-19, head_angle=3, head_x=0,
                    hammer_angle=60, hammer_reach=31, grip_x=31, grip_y=-39, cloak_top_angle=106,
                    cloak_hem_angle=112,
                ),
            ),
            (1, REST),
        ],
        spaced(16, 0.06, 0.97),
    )
    for pose, shake in zip(poses, (2, -2, 1.6, -1.4, 1, -0.7)):
        for name in ("hip_x", "neck_x", "grip_x"):
            pose[name] += shake
    return flutter(poses, 0.07, 0.08)


def death() -> list[Pose]:
    """Only the fall on the back; the rest of the animation comes from the picture."""
    return flutter(
        interpolate(
            [
                (0, hurt()[1]),
                (
                    0.35,
                    dict(
                        hip_x=-2, hip_y=-25, neck_x=-17, neck_y=-42, head_angle=-38, head_x=-9,
                        head_y=-13, grip_x=12, grip_y=-34, hammer_angle=-28, hammer_reach=42,
                        cloak_top_angle=60, cloak_hem_angle=20, back_foot_x=9, back_foot_y=-12,
                        back_toe_angle=-40, front_foot_x=19, front_foot_y=-18, front_toe_angle=-50,
                        flap_length=0,
                    ),
                ),
                (
                    0.7,
                    dict(
                        hip_x=1, hip_y=-13, neck_x=-17, neck_y=-23, head_angle=-55, head_x=-12,
                        head_y=-7, grip_x=8, grip_y=-19, hammer_angle=-12, hammer_reach=44,
                        cloak_top_angle=40, cloak_hem_angle=5, cloak_length=33, back_foot_x=19,
                        back_foot_y=-6, back_toe_angle=-40, front_foot_x=24, front_foot_y=-14,
                    ),
                ),
                (
                    1,
                    dict(
                        hip_x=2, hip_y=-7, neck_x=-15, neck_y=-11, head_angle=-68, head_x=-14,
                        head_y=-4, grip_x=10, grip_y=-9, hammer_angle=1, hammer_reach=44,
                        cloak_top_angle=15, cloak_hem_angle=0, back_foot_x=22, back_foot_y=-2,
                        front_foot_x=26, front_foot_y=-4, back_toe_angle=0, front_toe_angle=0,
                    ),
                ),
            ],
            spaced(11, 0.05, 1),
        ),
        0.06,
        0.08,
    )


ANIMATIONS = {
    function.__name__: function
    for function in (
        idle,
        run_start,
        run,
        run_stop,
        jump_start,
        jump,
        air_ready,
        fall,
        land,
        dash,
        dash_shoulder,
        attack,
        attack_shoulder,
        hurt,
        death,
    )
}


def poses_of(animation: str) -> list[Pose]:
    poses = ANIMATIONS[animation]()
    for pose in poses:
        # On its way between the ground and the shoulder the shaft passes behind the head
        if 8 < pose["hammer_angle"] < 87 and pose["grip_y"] < -30:
            pose["hammer_in_front"] = 0
    return poses
