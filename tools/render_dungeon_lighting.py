"""Capture the deck under three held lights and the conservatory during one storm pulse."""
import argparse
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat

ROOT = Path(__file__).resolve().parents[1]
SEED = 137
DECK = (17, .50, 40, -64)
GLASSHOUSE = (9, .10, 0, 0)


def measure_profiles(temp, executable):
    """Read reach, fog and the actual strike onset from the production lighting sampler."""
    includes = ROOT.parent / 'Mecha-Hack-XR/include'
    cache = executable.parent / 'CMakeCache.txt'
    if cache.is_file():
        for line in cache.read_text().splitlines():
            if line.startswith('MECHA_HACK_XR_DIR:PATH='):
                includes = Path(line.split('=', 1)[1]) / 'include'
    source = temp / 'light_profile.cpp'
    source.write_text(r'''#include "dungeon_light.hpp"
#include <cstdlib>
#include <iomanip>
#include <iostream>
using namespace vesper::vr;
int main(int argc, char** argv) {
    if(argc!=4)return 1;
    unsigned seed=std::stoul(argv[1]), deck=std::stoul(argv[2]), storm=std::stoul(argv[3]);
    auto lamps=dungeonLighting(deck,seed,.45);
    for(auto kind:{LampKind::Tallow,LampKind::BlueSalt,LampKind::WatchBeam})
        lamps.addHand(kind,{0,0,0},{0,0,-1});
    double lo=0,hi=0;
    for(int millisecond=1;millisecond<=17000;++millisecond){
        hi=millisecond*.001;lo=hi-.001;
        if(dungeonLighting(storm,seed,lo).flash==0 && dungeonLighting(storm,seed,hi).flash>0)break;
    }
    for(int i=0;i<32;++i){
        double t=(lo+hi)*.5;
        if(dungeonLighting(storm,seed,t).flash>0)hi=t;else lo=t;
    }
    auto before=dungeonLighting(storm,seed,hi-.05), strike=dungeonLighting(storm,seed,hi+.05);
    if(before.flash!=0 || strike.flash<=0)return 2;
    std::cout<<std::setprecision(12)<<"["<<hi<<","<<lamps.transmission(4);
    for(unsigned i=0;i<lamps.count;++i)std::cout<<","<<lamps.points[i].radius;
    std::cout<<","<<before.transmission(4)<<","<<strike.transmission(4)<<"]";
}''')
    program = temp / 'light_profile'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-O2', '-I', str(ROOT/'native'),
                    '-I', str(includes), str(source), '-o', str(program)], check=True)
    return json.loads(subprocess.check_output([program, str(SEED), str(DECK[0]//3), str(GLASSHOUSE[0]//3)]))


def capture(executable, view, lamp, seconds, output):
    chamber, fraction, yaw, pitch = view
    env = os.environ.copy()
    env.setdefault('SDL_VIDEODRIVER', 'offscreen')
    subprocess.run([str(executable), '--root', str(ROOT), '--chamber', str(chamber), '--seed', str(SEED),
                    '--playspace', '4', '4', '--view-fraction', str(fraction), '--look-yaw', str(yaw),
                    '--look-pitch', str(pitch), '--time', str(seconds), '--lamp', lamp, '--preview', str(output)],
                   env=env, check=True)
    with Image.open(output) as image:
        return image.convert('RGB')


def validate(frames):
    # The middle of the frame contains masonry, flooring and rails. The lamp and
    # hands are below this sample. Check all pairings, not just the emissive lamp model.
    samples = [frame.crop((int(frame.width*.24), int(frame.height*.19),
                           int(frame.width*.83), int(frame.height*.70))) for frame in frames]
    for i in range(1, 4):
        for j in range(i):
            change = sum(ImageStat.Stat(ImageChops.difference(samples[i], samples[j])).mean)/3
            if change < 1.6:
                raise ValueError(f'Hand lamp views {j}/{i} have insufficient surface contrast ({change:.2f})')
    luma = [ImageStat.Stat(sample.convert('L')).mean[0] for sample in samples[4:]]
    if luma[1] < luma[0]+8:
        raise ValueError('Storm sample missed the window flash')


def sheet(frames, profile, output):
    onset, still_air, amber, salt, beam, old_air, lit_air = profile
    width, height, pad, gap = 540, 405, 18, 12
    top, row, section = 75, height+45, 77
    board = Image.new('RGB', (pad*2 + 2*width + gap, top + 3*row + section + pad), '#202127')
    font = ImageFont.load_default_imagefont()
    def label(x, y, text, color, scale=2):
        mask = Image.new('L', (len(text)*7+2, 14))
        ImageDraw.Draw(mask).text((0, 0), text, fill=255, font=font)
        mask = mask.resize((mask.width*scale, mask.height*scale), Image.Resampling.NEAREST)
        board.paste(color, (x, y), mask)

    label(pad, 6, 'ASTRAL SCRIPTORIUM  /  Handheld illumination', '#ede0c3')
    label(pad, 38, f'Matched deck views. Fog transmits {still_air:.0%} of surface light at 4 m.', '#b4b5bc')
    caption = [
        ('Fixtures only', 'Hand lamp off'),
        ('Tallow flame', f'{amber:.2f} m radius'),
        ('Blue salt', f'{salt:.2f} m radius'),
        ('Shuttered watch beam', f'{beam:.2f} m cone'),
        ('Before strike', f't {onset-.05:.3f} s  |  fog {old_air:.0%}'),
        ('Strike peak', f't {onset+.05:.3f} s  |  fog {lit_air:.0%}'),
    ]
    for i, (frame, (name, detail)) in enumerate(zip(frames, caption)):
        x = pad + (i % 2)*(width+gap)
        y = top + (i//2)*row + (section if i>=4 else 0)
        board.paste(frame.resize((width, height), Image.Resampling.LANCZOS), (x, y))
        label(x+3, y+height+6, name, '#f1e9d7')
        label(x+width-(len(detail)*12)-4, y+height+6, detail, '#c9beaa')
    y = top + 2*row
    label(pad, y+4, 'WINTER CONSERVATORY  /  Lightning through glass', '#ede0c3')
    label(pad, y+37, 'Hand lamp off. Same window, 100 ms apart. Fog values are transmission at 4 m.', '#b4b5bc')
    board.save(output, quality=93, subsampling=0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', nargs='?', type=Path, default=ROOT/'build/dungeon_xr')
    parser.add_argument('--output', type=Path, default=ROOT/'review/dungeon-lighting.jpg')
    args = parser.parse_args()
    exe = args.executable.resolve()
    with TemporaryDirectory() as directory:
        temp = Path(directory)
        profile = measure_profiles(temp, exe)
        frames = [capture(exe, DECK, lamp, .45, temp/(lamp+'.png')) for lamp in ('off','amber','salt','beam')]
        for i, delta in enumerate((-.05, .05)):
            frames.append(capture(exe, GLASSHOUSE, 'off', profile[0]+delta, temp/f'storm{i}.png'))
        validate(frames)
        sheet(frames, profile, args.output)


if __name__ == '__main__':
    main()
