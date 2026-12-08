#!/usr/bin/env python3
"""Exercise complete-build CLI and failure handling with stub native tooling."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Tests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.repo = self.root/'repo'
        for sub in ('tools','windows/win31','tests/exes'):
            (self.repo/sub).mkdir(parents=True)
        for name in ('build-palwin31-complete.sh','driver-name.sh'):
            shutil.copyfile(ROOT/'tools'/name,self.repo/'tools'/name)
        self.bin=self.root/'bin';self.bin.mkdir()
        self.log=self.root/'calls.txt'
        self.donor=self.root/'local vga.drv'
        self.donor.write_bytes(b'not a real driver')
        self.env=dict(os.environ,PATH=str(self.bin)+os.pathsep+os.environ['PATH'],
                      PAL_BUILD_TEST_LOG=str(self.log))
        self.script(self.repo/'windows/win31/build-palwin31.sh', '''
echo "native ET4K $PAL_RESOURCE_ORIGINAL" >> "$PAL_BUILD_TEST_LOG"
touch tests/exes/PET4K31.DRV
''')
        self.script(self.repo/'windows/win31/build-palddi.sh', '''
test "$PAL_S3_BUILD" = 1
echo "native S3T64 $PAL_RESOURCE_ORIGINAL" >> "$PAL_BUILD_TEST_LOG"
touch tests/exes/PS3T6431.DRV
''')
        self.script(self.bin/'python3', '''
printf 'python %s\\n' "$*" >> "$PAL_BUILD_TEST_LOG"
case "$*" in
    *--verify*) test "${PAL_FAIL_VERIFY:-0}" = 0 ;;
esac
''')
        self.script(self.bin/'wrc', '''
echo "wrc $*" >> "$PAL_BUILD_TEST_LOG"
test "${PAL_FAIL_WRC:-0}" = 0
''')

    def script(self,path,body):
        path.write_text('#!/bin/sh\nset -eu\n'+body)
        path.chmod(0o755)

    def run_build(self,*args,**env):
        return subprocess.run(['sh',str(self.repo/'tools/build-palwin31-complete.sh'),*args],
                              cwd=self.root,env=dict(self.env,**env),
                              text=True,capture_output=True)

    def calls(self):
        return self.log.read_text() if self.log.exists() else ''

    def test_original_default_and_alias(self):
        for args,target,name in (((),'ET4K','PET4K31'),(('ET4K',),'ET4K','PET4K31'),
                                 (('S3T64',),'S3T64','PS3T6431'),
                                 (('--original','S3T64'),'S3T64','PS3T6431')):
            with self.subTest(args=args):
                self.log.write_text('')
                p=self.run_build(*args)
                self.assertEqual(p.returncode,0,p.stderr)
                self.assertIn('native %s 1'%target,self.calls())
                self.assertIn('generate-win31-resources.py --name %s --output'%name,self.calls())
                self.assertIn('generate-win31-resources.py --name %s --verify'%name,self.calls())
                self.assertNotIn('win31_trial_resources.py',self.calls())

    def test_donor_explicit_and_legacy(self):
        for args in (('--donor',self.donor.name,'S3T64'),(self.donor.name,'S3T64')):
            self.log.write_text('')
            p=self.run_build(*args)
            self.assertEqual(p.returncode,0,p.stderr)
            self.assertIn('native S3T64 0',self.calls())
            self.assertIn('win31_trial_resources.py %s --extract'%self.donor,self.calls())
            self.assertIn('win31_trial_resources.py %s --verify'%self.donor,self.calls())
            self.assertNotIn('generate-win31-resources.py',self.calls())

    def test_rejects_invalid_before_native(self):
        for args in (('--donor',),('--original','NOPE'),('ET4K','extra'),
                     ('--wat',),('missing.drv',),('--donor',self.donor.name,'NOPE')):
            self.assertNotEqual(self.run_build(*args).returncode,0)
        self.assertEqual(self.run_build('--help').returncode,0)
        self.assertEqual(self.calls(),'')

    def test_failed_bind_and_verify_remove_candidate(self):
        for var in ('PAL_FAIL_WRC','PAL_FAIL_VERIFY'):
            self.log.write_text('')
            p=self.run_build('S3T64',**{var:'1'})
            self.assertNotEqual(p.returncode,0)
            self.assertNotIn('Ready to copy',p.stdout)
            self.assertFalse((self.repo/'tests/exes/PS3T6431.DRV').exists())
            self.assertNotIn('check_win31_imports.py',self.calls())


if __name__=='__main__':
    unittest.main()
