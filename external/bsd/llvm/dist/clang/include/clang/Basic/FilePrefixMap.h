//===--- FilePrefixMap.h - Replace file name prefixes -----------*- C++ -*-===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//
///
/// \file
/// \brief The mapping given with -ffile-prefix-map=old=new.  MINIX addition:
/// it keeps the build directories out of object files.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_FILEPREFIXMAP_H
#define LLVM_CLANG_BASIC_FILEPREFIXMAP_H

#include "llvm/ADT/StringRef.h"
#include <string>
#include <utility>
#include <vector>

namespace clang {

typedef std::vector<std::pair<std::string, std::string> > FilePrefixMap;

/// \brief Replace the prefix of \p Path.  As in GCC, the option given last is
/// tried first, and only one is applied.
inline std::string remapFilePrefix(const FilePrefixMap &Map,
                                   llvm::StringRef Path) {
  for (FilePrefixMap::const_reverse_iterator I = Map.rbegin(), E = Map.rend();
       I != E; ++I)
    if (Path.startswith(I->first))
      return I->second + Path.substr(I->first.size()).str();
  return Path.str();
}

} // end namespace clang

#endif
