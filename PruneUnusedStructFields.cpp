#include "PruneUnusedStructFields.h"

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

void PruneUnusedStructFieldsImpl::processGEP(GetElementPtrInst* aExpr) {
	// errs() << *aExpr << "\n";
	auto* type = aExpr->getSourceElementType();
	if (auto* sType = dyn_cast<StructType>(type)) {
		auto itr = fStructTypes.find(sType);
		if (itr == fStructTypes.end()) {
			return;
		}

		StructInfo& info = itr->second;
		errs() << *sType << "\n";
		if (aExpr->getNumIndices() >= 2) {
			auto* idx = dyn_cast<ConstantInt>(aExpr->getOperand(2));
			if (!idx) {
				info.fCandidate = false;
				return;
			}

			unsigned int idxValue = idx->getZExtValue();
			errs() << "field: " << idxValue << "\n";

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
					errs() << "used\n";
					info.fFields.set(idxValue);
				}
			}
		} else {
			// case: pointer arithmetic on whole struct type (p + 1)
			info.fCandidate = false;
		}
	}
}

void PruneUnusedStructFieldsImpl::analyzeFcn(Module& aModule) {
	for (Function &fcn: aModule) {
		errs() << "function: " << fcn.getName() << "\n";
		for (Instruction &inst: instructions(fcn)) {
			if (auto* gep = dyn_cast<GetElementPtrInst>(&inst)) {
				processGEP(gep);
			}
		}
		errs() << "\n";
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
