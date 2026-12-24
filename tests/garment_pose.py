"""An imported garment on the moving body, offline: do the sleeves go with the arms, does the skin stay under the cloth?

tests/garment_pose.cpp makes jackets of its own (one closed piece, sleeves and trunk grown together, as sculpted and generated
models have it), gives them to the real converter and puts the finished garment into six poses with the weights it was given:
as built, standing, a hand on the hip, arms forward, arms up, walking. The body is the converter's built-in one, so no game
data is needed. For the arms it counts how much of them lies inside the sleeve; for the cloth how much is torn long.

0.42.0 left hanging sleeves beside the body: the arm was inside for 16 to 64 of 100. 0.42.1 did not find the legs of trousers
that come with shoes in the same file (the farthest cloth from the waist is the tip of a shoe) and left the shoes where they stood,
beside the feet: a third of a foot was inside, or less. MODMEE_GAME_REFERENCE=<folder with the
bodies made from the game's files> repeats the hanging sleeves on the real bodies; without it that part is skipped.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
src = root / 'source/src'
# (near and far are macros in the Windows headers: a variable of that name compiles here and not there)
FLAGS = ['clang++', '-std=c++20', '-O1', '-I', str(src), '-DMGS_TEST_PINS', '-Wall', '-Wextra', '-Dnear=', '-Dfar=']
if 'limb_part(' in (src / 'garment_studio/gs_body.hpp').read_text():
    FLAGS.append('-DPOSE_LIMB_PART')
if 'joints_of(' in (src / 'garment_studio/gs_fit.hpp').read_text(encoding='utf-8'):
    FLAGS.append('-DPOSE_JOINTS_OF')
POSES = ('built', 'standing', 'hip', 'forward', 'up', 'walking')
# the least share of each arm inside the sleeve, in percent (measured: a few points more). The built-in arm has rings only at
# the shoulder and the elbow, so the upper arm bends like a hose and shows more than a real one, most of all with a hand on the hip.
LEAST = {'hanging': dict(built=85, standing=78, hip=71, forward=67, up=73, walking=74),
         'sloping': dict(built=96, standing=94, hip=68, forward=90, up=89, walking=88),
         'tee': dict(built=97, standing=97, hip=63, forward=96, up=92, walking=91),
         'lying': dict(built=97, standing=97, hip=63, forward=96, up=92, walking=91),  # (the same, with z up in the file)
         'game': dict(built=98, standing=98, hip=93, forward=95, up=97, walking=96)}

wrong = []


def check(ok, what):
    if not ok:
        wrong.append(what)


def run(*a):
    r = subprocess.run([str(q) for q in a], capture_output=True, text=True, timeout=300)
    if r.returncode:
        raise SystemExit('%s: %s' % (' '.join(str(q) for q in a[1:4]), (r.stdout + r.stderr)[-1500:]))
    return r.stdout


# what the player says it is; the others are tops
KIND = dict(vest='vest', flaps='vest', shorts='bottom', braces='bottom', trousers='bottom', hat='hat', crown='hat', helmet='hat', glasses='glasses', lenses='glasses', card='glasses', boots='shoes', pairs='shoes', joined='shoes')
KIND['lying-trousers'] = 'bottom'
KIND['outfit'] = KIND['grown-outfit'] = 'bottom'
# trousers with shoes below them, the feet further apart than the leads': separate pieces, or all in one
LEGGED = ('outfit', 'grown-outfit')
SEATED = ('shorts', 'braces', 'trousers', 'lying-trousers', 'hat', 'crown', 'helmet', 'glasses', 'lenses', 'card', 'boots', 'pairs', 'joined')


# How programs name their bones: hips, spine, chest, neck, head | of a limb's side: collar bone, upper arm, forearm, hand, thigh,
# calf, foot, toes | what stands for left and right | helpers that are no joint. (None: that skeleton has no name for it)
BONES = {
    'Mixamo': ('mixamorig:Hips mixamorig:Spine mixamorig:Spine2 mixamorig:Neck mixamorig:Head',
               'mixamorig:%sShoulder mixamorig:%sArm mixamorig:%sForeArm mixamorig:%sHand mixamorig:%sUpLeg mixamorig:%sLeg mixamorig:%sFoot mixamorig:%sToeBase',
               'Left Right', 'mixamorig:LeftHandThumb1 mixamorig:HeadTop_End'),
    'Unreal': ('pelvis spine_01 spine_03 neck_01 head', 'clavicle_%s upperarm_%s lowerarm_%s hand_%s thigh_%s calf_%s foot_%s ball_%s', 'l r',
               'root ik_hand_l ik_foot_root upperarm_twist_01_l index_01_l'),
    'Biped': ('Bip01_Pelvis Bip01_Spine Bip01_Spine2 Bip01_Neck Bip01_Head',
              'Bip01_%s_Clavicle Bip01_%s_UpperArm Bip01_%s_Forearm Bip01_%s_Hand Bip01_%s_Thigh Bip01_%s_Calf Bip01_%s_Foot Bip01_%s_Toe0', 'L R',
              'Bip01 Bip01_L_Finger0 Bip01_HeadNub'),
    'VRoid': ('J_Bip_C_Hips J_Bip_C_Spine J_Bip_C_UpperChest J_Bip_C_Neck J_Bip_C_Head',
              'J_Bip_%s_Shoulder J_Bip_%s_UpperArm J_Bip_%s_LowerArm J_Bip_%s_Hand J_Bip_%s_UpperLeg J_Bip_%s_LowerLeg J_Bip_%s_Foot J_Bip_%s_ToeBase',
              'L R', 'J_Sec_Hair1_01 J_Bip_L_Little1'),
    'Rigify': ('DEF-spine DEF-spine.001 DEF-spine.003 DEF-spine.004 DEF-spine.006',
               'DEF-shoulder.%s DEF-upper_arm.%s DEF-forearm.%s DEF-hand.%s DEF-thigh.%s DEF-shin.%s DEF-foot.%s DEF-toe.%s', 'L R',
               'DEF-f_index.01.L DEF-pelvis.L'),
    'DAZ': ('hip abdomenLower chestUpper neckLower head', '%sCollar %sShldrBend %sForearmBend %sHand %sThighBend %sShin %sFoot %sToe', 'l r',
            'lShldrTwist lForearmTwist lThighTwist lIndex1'),
    'Character Creator': ('CC_Base_Hip CC_Base_Waist CC_Base_Spine02 CC_Base_NeckTwist01 CC_Base_Head',
                          'CC_Base_%s_Clavicle CC_Base_%s_Upperarm CC_Base_%s_Forearm CC_Base_%s_Hand CC_Base_%s_Thigh CC_Base_%s_Calf CC_Base_%s_Foot '
                          'CC_Base_%s_ToeBase', 'L R', 'CC_Base_L_UpperarmTwist01 CC_Base_L_ThighTwist01 CC_Base_BoneRoot'),
    'VRChat': ('Hips Spine Chest Neck Head', '%s_shoulder %s_arm %s_elbow %s_wrist %s_leg %s_knee %s_ankle %s_toe', 'Left Right', 'Armature IndexFinger1_L'),
    'Quaternius': ('Hips Abdomen Torso Neck Head', 'Shoulder.%s UpperArm.%s LowerArm.%s Fist.%s UpperLeg.%s LowerLeg.%s Foot.%s Toes.%s', 'L R', 'Thumb1.L'),
    'Maya': ('char_pelvis_jnt char_spineA_jnt char_spineC_jnt char_neckA_jnt char_head_jnt',
             'char_%s_clav_jnt char_%s_shoulder_jnt char_%s_elbow_jnt char_%s_wrist_jnt char_%s_hip_jnt char_%s_knee_jnt char_%s_ankle_jnt char_%s_ball_jnt',
             'lf rt', 'char_root_jnt char_lf_indexA_jnt'),
    'Second Life': ('mPelvis mTorso mChest mNeck mHead', 'mCollar%s mShoulder%s mElbow%s mWrist%s mHip%s mKnee%s mAnkle%s mToe%s', 'Left Right', 'mEyeLeft'),
    'Source 2': ('pelvis spine_0 spine_2 neck_0 head', 'clavicle_%s arm_upper_%s arm_lower_%s hand_%s leg_upper_%s leg_lower_%s ankle_%s ball_%s', 'L R',
                 'arm_upper_L_TWIST finger_index_0_L'),
    'side in front': ('Pelvis Spine Chest Neck Head', '%sCollar %sUpperArm %sForearm %sHand %sThigh %sCalf %sFoot %sToe', 'L R', 'LThumb IKLeg'),
    'MikuMikuDance': ('下半身 上半身 上半身2 首 頭', '%s肩 %s腕 %sひじ %s手首 %s足 %sひざ %s足首 %sつま先', '左 右',
                      '全ての親 センター 左腕捩 左手捩 左足IK 左つま先ＩＫ 左親指1 左人指１ 両目'),
    'MikuMikuDance out of Blender': ('下半身 上半身 上半身2 首 頭', '肩.%s 腕.%s ひじ.%s 手首.%s 足.%s ひざ.%s 足首.%s つま先.%s', 'L R', '腕捩.L 人指１.L'),
}


def bones(exe):
    """every program's names for the same bones say the same joints"""
    limb = 'Clavicle Arm Forearm Hand Thigh Calf Foot Toe'.split()
    told = 0
    for who, (middle, limbs, sides, helpers) in BONES.items():
        names = middle.split() + [n % s for s in sides.split() for n in limbs.split()] + helpers.split()
        want = 'Hips Spine Spine Neck Head'.split() + [j + s for s in 'LR' for j in limb]
        want += ['-'] * (len(names) - len(want))
        got = run(exe, 'joints', *names).split()
        missed = ['%s is %s, not %s' % (n, g, w) for n, g, w in zip(names, got, want) if g != w]
        check(len(got) == len(names) and not missed, 'bones of %s: %s' % (who, ', '.join(missed)))
        told += not missed
    print('%-34s %d of %d programs\' names for the bones are told' % ('bones by their names', told, len(BONES)))
    # a shirt's skeleton without arms and head, and one bone that only begins with a joint's name
    check(run(exe, 'joints', 'LeftShoulder', 'RightShoulder', 'Spine', 'Hips').split() == ['ClavicleL', 'ClavicleR', 'Spine', 'Hips'], 'a vest\'s shoulders were taken for arms')
    check(run(exe, 'joints', 'spine', 'spine.001', 'spine.002', 'spine.004').split() == ['Spine'] * 4, 'any numbered spine is taken for Rigify\'s')


def one(exe, tmp, kind, sex, reference=None):
    """make the garment, fit it, measure it -> what was said while making, {pose: numbers} or how it sits, the fit's notes"""
    d = tmp / ('%s-%d%s' % (kind, sex, '-game' if reference else ''))
    job, plugins = d / 'job', d / 'plugins'
    job.mkdir(parents=True)
    (plugins / 'modmee_garments').mkdir(parents=True)
    if reference:
        (plugins / 'modmee_garments/reference').symlink_to(reference)
    model = d / 'jacket.obj'
    made = run(exe, 'make', 'hanging' if kind == 'flaps' else kind, sex, model)
    b = model.read_bytes()
    (job / 'plan.txt').write_text('\n'.join([
        'Modmee garment plan 1', 'source ' + str(model), 'source_sha256 ' + hashlib.sha256(b).hexdigest(), 'source_size %d' % len(b),
        'sex %d' % sex, 'kind ' + KIND.get(kind, 'top'), 'parts 0', 'colours 8', 'size 1.0000', 'width 1.0000', 'depth 1.0000', 'length 1.0000',
        'offset 0.0000 0.0000 0.0000', 'turn 0.0000 0.0000 0.0000', 'label jacket', 'end']) + '\n')
    run(exe, 'fit', '--job', job, '--plugins', plugins)
    if kind in SEATED or kind in LEGGED:
        said = run(exe, 'legs' if kind in LEGGED else 'seat', sex, job / 'fit.mgf', *([plugins] if reference else []))
        return made, said, (job / 'fit.txt').read_text()
    said = run(exe, 'measure', sex, job / 'fit.mgf', *([plugins] if reference else []))
    poses = {}
    for line in said.splitlines():
        m = re.fullmatch(r'(\w+) armL (\S+) armR (\S+) trunk through (\S+) bare (\S+) of (\S+) arms through (\S+) bare (\S+) of (\S+) torn (\S+) edge (\S+)', line)
        assert m, line
        v = [float(q) for q in m.groups()[1:]]
        poses[m[1]] = dict(arm=min(v[:2]), through=v[2], bare=v[3], trunk=v[4], torn=v[8], edge=v[9])
    assert tuple(poses) == POSES, said
    return made, poses, (job / 'fit.txt').read_text()


def seated(kind, name, said, game):
    """the right size, where it is worn: gaps in cm. (The built-in body has a step where its legs begin: shorts drawn for it are wide.)"""
    at = {m[1]: (int(m[2]), float(m[3]), float(m[4])) for m in re.finditer(r'(\w+) on (\d+) gap (\S+) least (\S+)', said)}

    def round_it(what, part, least, most):
        on, gap, near = at[part]
        check(on >= 23 and least < near and gap < most, '%s: %s %.1f cm off the skin on average, %.1f at the least (%d of 24 directions)' % (name, what, gap, near, on))
    if kind in ('shorts', 'trousers', 'lying-trousers'):
        round_it('the waistband', 'waist', 0.2, 2.0 if game else 4.0)
    elif kind in ('hat', 'crown', 'helmet'):
        round_it('the crown', 'head', -0.3, dict(hat=2.5, crown=3.5, helmet=4.5)[kind])
        over, edge = map(float, re.search(r'over the top (\S+) edge (\S+) below', said).groups())
        check(kind == 'crown' or -0.3 < over < 5, '%s: %.1f cm over the top of the head' % (name, over))
        check(dict(hat=8, crown=6, helmet=18)[kind] < edge < dict(hat=14, crown=10, helmet=30)[kind], '%s: its edge is %.1f cm below the top of the head' % (name, edge))
    elif kind in ('glasses', 'lenses', 'card'):
        face, head, height = map(float, re.search(r'face (\S+) beside the head (\S+) height (\S+) below', said).groups())
        check(-0.2 < face < 3, '%s: the lenses stand %.1f cm before the face' % (name, face))
        check(kind != 'glasses' or -0.2 < head < 2, '%s: the temples run %.1f cm beside the head' % (name, head))
        check(9.5 < height < 14, '%s: %.1f cm below the top of the head' % (name, height))
    else:
        shoes = int(re.search(r'(\d+) shoes', said)[1])
        check(shoes == 2, '%s: %d shoes' % (name, shoes))
        for side in ('left', 'right'):
            round_it('the %s shaft' % side, side, -0.3, 4)
        toes = [float(t) for t in re.findall(r'toe (\S+)', said)]
        check(len(toes) == 2 and min(toes) > -0.2, '%s: the toes reach %.1f cm out of the shoe' % (name, -min(toes)))


def main():
    reference = os.environ.get('MODMEE_GAME_REFERENCE')
    with TemporaryDirectory(prefix='modmee-pose-') as t:
        tmp = Path(t)
        exe = tmp / 'pose'
        subprocess.run([*FLAGS, str(root / 'tests/garment_pose.cpp'), '-o', str(exe)], check=True)
        bones(exe)
        # (flaps: the hanging jacket given as a vest. What hangs beside the body then is a flap or a strap, as on a life jacket)
        work = [(k, s, None) for k in ('hanging', 'sloping', 'tee', 'lying', 'vest', 'flaps', 'ruff', *SEATED, *LEGGED) for s in (1, 2)]
        if reference and Path(reference).is_dir():
            work += [(k, s, Path(reference).resolve()) for k in ('hanging', *SEATED, *LEGGED) for s in (1, 2)]
        else:
            print('skipped: the bodies made from the game\'s files (MODMEE_GAME_REFERENCE is not set)')
        with ThreadPoolExecutor(3) as pool:
            got = list(pool.map(lambda w: one(exe, tmp, *w), work))
    for (kind, sex, ref), (made, poses, notes) in zip(work, got):
        name = '%s, %s%s' % (kind, 'Lucia' if sex == 2 else 'Jason', ', the game\'s body' if ref else '')
        far = int(re.search(r'(\d+) joined with a far one', made)[1])
        check(far == 0, '%s: %d points of the file count as one with a point far away' % (name, far))
        # out of a program with z up it lies on its back in the file; a flat ruff looks as if it did
        lies = kind.startswith('lying')
        check(('set upright' in notes) == lies, '%s: %s' % (name, 'it was not set upright' if lies else 'it was turned over'))
        if kind == 'ruff':
            continue
        if kind in LEGGED:
            print('%-34s inside: %s' % (name, poses.strip()))
            share = {m[1]: float(m[2]) for m in re.finditer(r'(\w+) (\d+\.\d)', poses)}
            check(sorted(share) == ['footL', 'footR', 'legL', 'legR'] and min(share['legL'], share['legR']) >= 97, '%s: %s of 100 of a leg inside the trousers' % (name, min(share['legL'], share['legR'])))
            check(min(share['footL'], share['footR']) >= 80, '%s: %s of 100 of a foot inside the shoe' % (name, min(share['footL'], share['footR'])))
            # (on the bodies of the game itself these trousers can already lie well: up to 2 degrees nothing is turned, nothing is said)
            check(ref is not None or 'trouser legs laid on the legs' in notes, '%s: the trouser legs were not found' % name)
            check(('the shoes in the file go on the feet' in notes) == (kind == 'outfit'), '%s: %s' % (name, 'the shoes were not found' if kind == 'outfit' else 'shoes were cut out of one piece'))
            continue
        if kind in SEATED:
            print('%-34s %s' % (name, poses.strip()))
            if kind == 'braces':
                check('sized by its waist' not in notes, '%s: the braces were taken for a waistband' % name)
                continue
            seated(kind, name, poses, bool(ref))
            continue
        print('%-34s arm inside %s, torn %.1f, longest edge %.1f cm' % (name, ' '.join('%s %.0f' % (p, q['arm']) for p, q in poses.items()),
                                                                        max(q['torn'] for q in poses.values()), poses['built']['edge']))
        if kind in ('vest', 'flaps'):
            check('sleeves' not in notes, '%s: a vest has no sleeves, but the fit says: %s' % (name, ' / '.join(l for l in notes.splitlines() if 'sleeves' in l)))
        elif kind == 'hanging':
            check('sleeves cut free' in notes and 'sleeves laid on the arms' in notes, '%s: the fit does not say what it did to the sleeves' % name)
        if kind == 'flaps':
            continue
        # nothing is drawn out into a strand: standing the way the garment is built, no edge of the cloth is longer than a hand is
        # wide (under the built-in arm, which bends like a hose, the hanging sleeve is drawn out more)
        check(poses['built']['edge'] < (24 if kind == 'hanging' and not ref else 8), '%s: an edge of %.1f cm as built' % (name, poses['built']['edge']))
        check(max(q['torn'] for q in poses.values()) < 2.6, '%s: %.1f of 100 edges torn long' % (name, max(q['torn'] for q in poses.values())))
        for pose, q in poses.items():
            if kind == 'vest':  # no sleeves are made up, the cloth stays with the trunk
                check(q['arm'] < 30 and q['torn'] == 0, '%s, %s: a vest got sleeves (%.0f of 100, torn %.1f)' % (name, pose, q['arm'], q['torn']))
                continue
            least = LEAST['game' if ref else kind][pose]
            check(q['arm'] >= least, '%s, %s: %.0f of 100 of an arm inside the sleeve, at least %d' % (name, pose, q['arm'], least))
            check(q['through'] < q['trunk'] * .045, '%s, %s: %.0f cm2 of the trunk through the cloth' % (name, pose, q['through']))
    if wrong:
        print('garment_pose: FAIL (%d)' % len(wrong))
        for w in wrong:
            print('  ' + w)
        return 1
    print('garment_pose: PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
