#!/usr/bin/env python3
# rootspy_macro_codegen.py
# ------------------------
# Port of RootSpyMacroCodeGen in SBMS/sbms.py: embed a ROOT macro file as
# a C++ string and register it with the ROOTSpy system if ROOTSpy is
# loaded (the registration goes through dlsym, so the generated code is
# self-contained — no ROOTSPY package needed at build or run time).
#
# Usage: rootspy_macro_codegen.py <macro.C> <output.cc>
#
# The line escaping matches the SCons generator character for character,
# including the trailing-character drop of the last line when the macro
# file does not end in a newline.

import os
import sys


def main(source, target):
    base = os.path.basename(source[:-2])
    class_name = '%s_rootspy_class' % base

    with open(source) as fin, open(target, 'w') as fout:
        fout.write('#include <dlfcn.h>\n')
        fout.write('#include <iostream>\n')
        fout.write('#include <string>\n')
        fout.write('using namespace std;\n')
        fout.write('static string macro_data=""\n')
        for line in fin:
            line = line.replace('"', '\\"')
            line = line.replace('\r', '')
            line = line.replace('\\#', '\\\\#')
            fout.write('"%s\\n"\n' % line[:-1])
        fout.write(';\n')
        fout.write('class %s{\n' % class_name)
        fout.write('   public:\n')
        fout.write('   typedef void rmfcn(string, string, string);\n')
        fout.write('   %s(){\n' % class_name)
        fout.write(
            '      rmfcn* fcn = (rmfcn*)dlsym(RTLD_DEFAULT,'
            ' "REGISTER_ROOTSPY_MACRO");\n')
        fout.write('      if(fcn) (*fcn)("%s","/", macro_data);\n' % base)
        fout.write('   }\n')
        fout.write('};\n')
        fout.write('static %s tmp;' % class_name)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit('usage: rootspy_macro_codegen.py <macro.C> <output.cc>')
    main(sys.argv[1], sys.argv[2])
