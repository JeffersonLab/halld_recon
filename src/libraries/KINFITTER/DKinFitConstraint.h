#ifndef _DKinFitConstraint_
#define _DKinFitConstraint_

#include <memory>
#include <set>

#include "DResettable.h"
#include "DKinFitParticle.h"

using namespace std;

class DKinFitConstraint : public DResettable //purely virtual: cannot directly instantiate class, can only inherit from it
{
	public:
		//R7-27: order of creation (DKinFitUtils), used to order sets of constraints instead of their address
		size_t Get_CreationIndex(void) const{return dCreationIndex;}
		void Set_CreationIndex(size_t locCreationIndex){dCreationIndex = locCreationIndex;}
		virtual set<shared_ptr<DKinFitParticle>> Get_AllParticles(void) const = 0;
		virtual void Print_ConstraintInfo(void) const = 0;
		// ACQUIRE DEREFENCED OUTPUT STREAM
		ostream& Get_DebugStream(void) const { return *dDebugStream; }
		// SET OUTPUT STREAM
		void Set_DebugStream(ostream* out_stream) { dDebugStream = out_stream; }
	protected:
		virtual ~DKinFitConstraint(void) = 0; //forces abstractness
	private:
	    ostream* dDebugStream = &cout;
		size_t dCreationIndex = 0;
};

//R7-27: sets of constraints follow the creation order, not the heap address
inline bool DKinFit_CreationLess(const DKinFitConstraint* lhs, const DKinFitConstraint* rhs)
{
	if((lhs == nullptr) || (rhs == nullptr) || (lhs->Get_CreationIndex() == rhs->Get_CreationIndex()))
		return lhs < rhs;
	return lhs->Get_CreationIndex() < rhs->Get_CreationIndex();
}
namespace std
{
	template<> struct less<shared_ptr<DKinFitConstraint>> {bool operator()(const shared_ptr<DKinFitConstraint>& lhs, const shared_ptr<DKinFitConstraint>& rhs) const{return DKinFit_CreationLess(lhs.get(), rhs.get());}};
}

inline DKinFitConstraint::~DKinFitConstraint(void){}

#endif // _DKinFitConstraint_
