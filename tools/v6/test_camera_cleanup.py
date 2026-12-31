"""Fault-inject the two actual board camera methods in an isolated host shim."""
import os
from pathlib import Path
import subprocess
import unittest

from baseline import ROOT


BOARD = ROOT / 'integration/v6/board/claw4-learning-v6/claw4_board.cc'
FIXTURE = ROOT / 'tools/v6/camera_cleanup_fixture.cc'
OUT = Path(os.environ.get('CLAW4_S02_OUT', ROOT / 'out/s02'))
CXX = Path(os.environ.get('CLAW4_S02_CXX',
                          'E:/workbuddy/toolchains/w64devkit-2.9.1/bin/g++.exe'))


def production_method(source: str, signature: str) -> str:
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 0
    for pos in range(opening, len(source)):
        if source[pos] == '{':
            depth += 1
        elif source[pos] == '}':
            depth -= 1
            if depth == 0:
                return source[start:pos + 1]
    raise AssertionError(f'unclosed production method: {signature}')


class CameraCleanupTest(unittest.TestCase):
    def test_retake_continue_and_upload_consent(self):
        OUT.mkdir(parents=True, exist_ok=True)
        ui = BOARD.with_name("learning_preview.cc").read_text(encoding="utf-8")
        ui = ui[ui.index("namespace camera_ui {"):]
        cpp = OUT / "camera_buttons.cc"
        exe = cpp.with_suffix(".exe")
        cpp.write_text(r'''
#include <atomic>
#include <cassert>
#include <cstring>
#include <string>
enum class P { Idle, Starting, Live, Snap, Frozen, Failed, Queued, Sending, Saved, Retry };
int starts=0,elapsed=700;
namespace photo {
std::atomic<bool> running{false},stop{false};
std::atomic<P> phase{P::Idle};
bool page=true;
const char* failure;
std::string jpeg;
constexpr int width=1,height=1;
unsigned short preview[3];
struct {bool ready;} slots;
void start(){++starts;}
}
using lv_event_t=int;
int *mode,*image,*main_btn,*retry,buttons[3],frames,sample_at,shown_at;
P shown;
bool closing=false;
void Show(int*,bool){}
int* lv_event_get_target_obj(int* e){return e;}
int lv_tick_elaps(int){return elapsed;}
''' + production_method(ui, 'void begin(){') + '\n' +
            production_method(ui, 'void click(lv_event_t* e){') + r'''
int main(){
  main_btn=buttons;retry=buttons+1;mode=buttons+2;
  begin(); assert(starts==1);
  for(auto state:{P::Frozen,P::Saved,P::Retry}){
    shown=state;photo::phase=state;photo::jpeg="original";
    click(state==P::Saved?main_btn:retry);
    assert(starts==1 && photo::phase==P::Starting && photo::jpeg.empty() && photo::page);
    shown=P::Live;photo::phase=P::Live;click(main_btn);
    assert(photo::phase==P::Snap);
    photo::phase=P::Frozen;click(main_btn);assert(photo::phase==P::Frozen);
    shown=P::Frozen;elapsed=50;click(main_btn);assert(photo::phase==P::Frozen);
    elapsed=700;click(main_btn);assert(photo::phase==P::Queued);
  }
  photo::stop=true;photo::running=false;shown=P::Saved;photo::phase=shown;
  click(main_btn);assert(starts==2 && !photo::stop);
}
''', encoding='utf-8')
        subprocess.run([str(CXX), '-std=c++17', str(cpp), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)

    def test_paper_preview_matches_rotated_photo(self):
        OUT.mkdir(parents=True, exist_ok=True)
        exe = OUT / "photo_pixels.exe"
        subprocess.run([str(CXX), "-std=c++17", "-I", str(BOARD.parent),
                        str(FIXTURE.with_name("photo_pixels_test.cc")), "-o", str(exe)],
                       check=True, capture_output=True)
        subprocess.run([str(exe)], check=True)

    def test_real_camera_methods_with_faults(self):
        self.assertTrue(CXX.is_file(), f'C++ compiler missing: {CXX}')
        source = BOARD.read_text(encoding='utf-8')
        methods = []
        for signature in ('    bool CaptureSingleCameraFrame() {',
                          '    void ProbeCameraSensor() {'):
            extracted = production_method(source, signature).strip()
            methods.append(extracted)
        # Qualify only the extracted production signatures for out-of-class use.
        methods[0] = methods[0].replace('bool CaptureSingleCameraFrame()',
                                        'bool Claw4Board::CaptureSingleCameraFrame()', 1)
        methods[1] = methods[1].replace('void ProbeCameraSensor()',
                                        'void Claw4Board::ProbeCameraSensor()', 1)
        fixture = FIXTURE.read_text(encoding='utf-8')
        self.assertIn('// INSERT_PRODUCTION_METHODS', fixture)
        OUT.mkdir(parents=True, exist_ok=True)
        cpp = OUT / 'camera_cleanup_generated.cc'
        exe = OUT / 'camera_cleanup_host.exe'
        cpp.write_text(fixture.replace('// INSERT_PRODUCTION_METHODS',
                                       '\n\n'.join(methods)), encoding='utf-8')
        env = os.environ.copy()
        env['PATH'] = str(CXX.parent) + os.pathsep + env['PATH']
        compile_result = subprocess.run(
            [str(CXX), '-std=c++17', '-Wall', '-Wextra', '-Werror',
             '-Wno-unused-parameter', str(cpp), '-o', str(exe)],
            capture_output=True, text=True, env=env)
        self.assertEqual(compile_result.returncode, 0, compile_result.stderr)
        run_result = subprocess.run([str(exe)], capture_output=True, text=True,
                                    env=env)
        self.assertEqual(run_result.returncode, 0,
                         run_result.stdout + run_result.stderr)
        self.assertIn('PASS: 27 production camera cleanup scenarios',
                      run_result.stdout)
        (OUT / 'camera_scenarios.log').write_text(run_result.stdout,
                                                  encoding='utf-8')


if __name__ == '__main__':
    unittest.main()
