#pragma once

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallBitVector.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Type.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace Impl {

class StructInfo {
 public:
	bool fCandidate{true};
	SmallBitVector fFields; // 1 - used; 0 - unused
};

class PruneUnusedStructFieldsImpl {
public:
	PruneUnusedStructFieldsImpl() = default;

	void doit(Module& aModule);

	const StructInfo* getInfo(StructType* aType) const {
		auto it = fStructTypes.find(aType);
		return it == fStructTypes.end() ? nullptr : &it->second;
	}

private:
	void markStructUnsafe(Type* aType);
	void getCandidate(Module& aModule);
	void processGEP(GetElementPtrInst* aExpr);
	void analyzeFcn(Module& aModule);

private:
	DenseMap<StructType*, StructInfo> fStructTypes;
}; // class PruneUnusedStructFieldsImpl

} // namespace Impl
