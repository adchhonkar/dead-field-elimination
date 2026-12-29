#pragma once

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallBitVector.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Type.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

namespace Impl {

struct StructInfo {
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
	bool isAllowedOrigin(Value* aPtr, StructType* aType);
	void checkUses(Value* aPtr, StructType* aType);
	void processAlloca(AllocaInst* aExpr);
	void processGEP(GetElementPtrInst* aExpr);
	void analyzeFcn(Module& aModule);

private:
	DenseMap<StructType*, StructInfo> fStructTypes;
}; // class PruneUnusedStructFieldsImpl

} // namespace Impl
