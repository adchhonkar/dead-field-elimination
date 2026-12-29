#include "PruneUnusedStructFields.h"

using namespace llvm;

namespace Impl {

void PruneUnusedStructFieldsImpl::markStructUnsafe(Type* aType) {
	if (auto* sType = dyn_cast<StructType>(aType)) {
		auto itr = fStructTypes.find(sType);
		if (itr != fStructTypes.end()) {
			itr->second.fCandidate = false;
		}
	}

	for (Type* type: aType->subtypes()) {
		markStructUnsafe(type);
	}
}

void PruneUnusedStructFieldsImpl::getCandidate(Module& aModule) {
	// collect every struct type
	for (StructType* sType: aModule.getIdentifiedStructTypes()) {
		StructInfo info;
		info.fFields = SmallBitVector(sType->getNumElements());
		fStructTypes[sType] = std::move(info);
	}

	// mark nested struct types non-candidate for lowering
	// TODO: support nested struct types
	for (StructType* sType: aModule.getIdentifiedStructTypes()) {
		for (Type* type: sType->subtypes()) {
			markStructUnsafe(type);
		}
	}

	// structs used by global variables
	// TODO: support global variables
	for (GlobalVariable& global: aModule.globals()) {
		markStructUnsafe(global.getValueType());
	}
}

bool PruneUnusedStructFieldsImpl::isAllowedOrigin(Value* aPtr, StructType* aType) {
	// alloca
	if (auto* alloca = dyn_cast<AllocaInst>(aPtr)) {
		return alloca->getAllocatedType() == aType;
	}

	// function argument
	return isa<Argument>(aPtr);
}

void PruneUnusedStructFieldsImpl::checkUses(Value* aPtr, StructType* aType) {
	for (User* user: aPtr->users()) {
		if (auto* gep = dyn_cast<GetElementPtrInst>(user)) {
			bool valid = gep->getPointerOperand() == aPtr && // aPtr is the base
				gep->getSourceElementType() == aType && // same struct type
				gep->getNumIndices() >= 2; // accesses a field, not p + 1
			if (valid) {
				continue;
			}
		} else if (auto* cmp = dyn_cast<ICmpInst>(user)) {
			if (isa<ConstantPointerNull>(cmp->getOperand(0)) ||
				isa<ConstantPointerNull>(cmp->getOperand(1))) {
				continue;
			}
		}

		// not in the allow list; unsafe to lower
		// Struct type is guaranteed to be present in the map at this point
		fStructTypes[aType].fCandidate = false;
	}
}

void PruneUnusedStructFieldsImpl::processAlloca(AllocaInst* aExpr) {
	auto* sType = dyn_cast<StructType>(aExpr->getAllocatedType());
	if (!sType) {
		return;
	}

	auto itr = fStructTypes.find(sType);
	if (itr == fStructTypes.end()) {
		return;
	}

	checkUses(aExpr, sType);
}

void PruneUnusedStructFieldsImpl::processGEP(GetElementPtrInst* aExpr) {
	auto* type = aExpr->getSourceElementType();
	if (auto* sType = dyn_cast<StructType>(type)) {
		auto itr = fStructTypes.find(sType);
		if (itr == fStructTypes.end()) {
			return;
		}

		StructInfo& info = itr->second;
		if (aExpr->getNumIndices() >= 2) {
			auto* idx = dyn_cast<ConstantInt>(aExpr->getOperand(2));
			if (!idx) {
				info.fCandidate = false;
				return;
			}

			if (!isAllowedOrigin(aExpr->getOperand(0), sType)) {
				info.fCandidate = false;
				return;
			}

			unsigned int idxValue = idx->getZExtValue();
			for (User *user: aExpr->users()) {
				auto* si = dyn_cast<StoreInst>(user);
				// The field can be marked unused, and is safe to lower if:
				// - it's a store
				// - the gep is at the pointer operand in a store instruction;
				//   a value is stored inside the field; safe. If the gep is at
				//   the value operand then it's a potential address escape
				// - the instruction is non-volatile
				bool isSafe = si && si->getPointerOperand() == aExpr && !si->isVolatile();
				if (!isSafe) {
					// used struct field
					info.fFields.set(idxValue);
				}
			}
		} else {
			// case: pointer arithmetic on whole struct type (p + 1)
			info.fCandidate = false;
		}

		checkUses(aExpr->getPointerOperand(), sType);
	}
}

void PruneUnusedStructFieldsImpl::analyzeFcn(Module& aModule) {
	for (Function &fcn: aModule) {
		for (Instruction &inst: instructions(fcn)) {
			if (auto* alloca = dyn_cast<AllocaInst>(&inst)) {
				processAlloca(alloca);
			} else if (auto* gep = dyn_cast<GetElementPtrInst>(&inst)) {
				processGEP(gep);
			}
		}
	}
}
	
void PruneUnusedStructFieldsImpl::doit(Module& aModule) {
	getCandidate(aModule);

	analyzeFcn(aModule);
}

} // namespace Impl

namespace {

struct PruneUnusedStructFieldsPass : PassInfoMixin<PruneUnusedStructFieldsPass> {
	PreservedAnalyses run(Module &M, ModuleAnalysisManager &) {
		Impl::PruneUnusedStructFieldsImpl xform;
		xform.doit(M);
		return PreservedAnalyses::all();
	}
};

} // namespace

// Entry point that opt looks up when loading the plugin.
extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo() {
	return {LLVM_PLUGIN_API_VERSION, "PruneUnusedStructFields", "0.1",
		[](PassBuilder &PB) {
            // Maps the name in -passes=prune-unused-struct-fields to the pass.
			auto registerPass = [](StringRef Name, ModulePassManager &MPM,
							   ArrayRef<PassBuilder::PipelineElement>) {
				if (Name != "prune-unused-struct-fields")
					return false;
				MPM.addPass(PruneUnusedStructFieldsPass());
				return true;
			};
            PB.registerPipelineParsingCallback(registerPass);
		}};

}

// cmake --build build && opt-18 -load-pass-plugin=build/libPruneUnusedStructFields.so -passes=prune-unused-struct-fields -disable-output input/point.opt.ll
