/**
 * @file helpers.cpp
 * @author Til Gärtner
 * @brief file containing some basic helper functions
 *
 */
#include "utils/helpers.h"
#include "utils/SolverNames.h"

#include <jem/base/IllegalInputException.h>
#include <jem/base/ObjectTraits.h>
#include <jive/util/Globdat.h>

namespace
{
typedef jem::Tuple<double, 3> Vec3;
typedef jem::Tuple<double, 3, 3> Mat3;

// fill a skew-symmetric matrix from a 3-vector
inline void skew3(Mat3 &S, const Vec3 &v)
{
  S = 0.;
  S(0, 1) = -1 * v[2];
  S(0, 2) = 1 * v[1];
  S(1, 2) = -1 * v[0];
  S(1, 0) = 1 * v[2];
  S(2, 0) = -1 * v[1];
  S(2, 1) = 1 * v[0];
}

// Coefficients of T(v) = I + a [v x] + b [v x]^2 and their derivatives in t = |v|^2: c = {a, da/dt, b, db/dt},
// a = (1 - cos x)/x^2, b = (x - sin x)/x^3, x = |v|. For t < 1 the power series a = sum_k (-t)^k/(2k+2)!,
// b = sum_k (-t)^k/(2k+3)! (9 terms, error < 1e-16), else the closed forms. Not sin/cos throughout: for small x they
// subtract nearly equal numbers (at x = 1e-4 about 8 digits of a are left) and x = 0 divides by zero.
void tangentCoeffs(double c[4], const double t)
{
  static const double A[9] = {1. / 2., -1. / 24., 1. / 720., -1. / 40320., 1. / 3628800., -1. / 479001600.,
                              1. / 87178291200., -1. / 20922789888000., 1. / 6402373705728000.};
  static const double B[9] = {1. / 6., -1. / 120., 1. / 5040., -1. / 362880., 1. / 39916800., -1. / 6227020800.,
                              1. / 1307674368000., -1. / 355687428096000., 1. / 121645100408832000.};
  if (t < 1.)
  {
    for (int i = 0; i < 4; i++)
      c[i] = 0.;
    for (int k = 8; k >= 0; k--)
    {
      c[0] = c[0] * t + A[k];
      c[2] = c[2] * t + B[k];
      if (k >= 1)
      {
        c[1] = c[1] * t + k * A[k];
        c[3] = c[3] * t + k * B[k];
      }
    }
    return;
  }
  const double x = sqrt(t);
  const double s = sin(x);
  const double co = cos(x);
  c[0] = (1. - co) / t;
  c[1] = (x * s - 2. * (1. - co)) / (2. * t * t);
  c[2] = (x - s) / (x * t);
  c[3] = (x * (1. - co) - 3. * (x - s)) / (2. * x * t * t);
}

// Kronecker delta
inline double kron(const int i, const int j)
{
  return i == j ? 1. : 0.;
}
} // namespace

namespace jive_helpers
{
Vector funcGrad(const Ref<Function> func, const Vector &args)
{
  Vector res(func->argCount());
  res = 0.;

  for (idx_t i = 0; i < func->argCount(); i++)
  {
    res[i] = func->getDeriv(i, args.addr());
  }

  return res;
}

Vector evalFuncs(const FuncUtils::FuncArray funcs, const Vector &args)
{
  Vector res(funcs.size());
  res = 0.;

  for (idx_t i = 0; i < funcs.size(); i++)
  {
    res[i] = funcs[i]->getValue(args.addr());
  }

  return res;
}

Matrix funcHessian(const Ref<Function> func, const Vector &args)
{
  const idx_t argc = func->argCount();

  Matrix res(argc, argc);
  Vector g1(argc), g2(argc);
  Vector x1(argc), x2(argc);
  double dx;

  for (idx_t iarg = 0; iarg < argc; iarg++)
  {
    dx = 1.0e-6 * args[iarg];

    if (jem::isTiny(dx))
    {
      res[iarg] = 0.0;
      continue;
    }

    x1 = args;
    x2 = args;
    x1[iarg] -= dx;
    x2[iarg] += dx;
    dx = x2[iarg] - x1[iarg];

    g1 = funcGrad(func, x1);
    g2 = funcGrad(func, x2);

    res[iarg] = (g2 - g1) / dx;
  }

  return res;
}

Matrix gradFuncs(const FuncUtils::FuncArray funcs, const Vector &args)
{
  const idx_t argc = funcs.size();

  Matrix res(argc, argc);

  for (idx_t iarg = 0; iarg < argc; iarg++)
  {
    for (idx_t jarg = 0; jarg < argc; jarg++)
    {
      res(iarg, jarg) = funcs[iarg]->getDeriv(jarg, args.addr());
    }
  }

  return res;
}

Matrix eye(const idx_t dim)
{
  Matrix ret(dim, dim);
  ret = 0.0;

  for (idx_t i = 0; i < dim; i++)
    ret(i, i) = 1.0;

  return ret;
}

void logMat(const Vector &rv, const Matrix &R)
{
  double theta;                                 // angle of rotation
  double tr_R = trace(R) <= 3. ? trace(R) : 3.; // trace of the matrix
  const double cosTheta = (tr_R - 1.) / 2.;

  // Near theta = pi (cos theta < -0.9) acos and the division by sin(theta) lose precision: angle from atan2, axis k
  // from (R + R^T)/2 - cos(theta) I = (1 - cos(theta)) k k^T, column with the largest diagonal entry (Spurrier's
  // idea, Jelenic & Crisfield 1999, CMAME, Note 5)
  if (cosTheta < -0.9)
  {
    const double c = cosTheta < -1. ? -1. : cosTheta;
    const double a[3] = {(R(2, 1) - R(1, 2)) / 2., (R(0, 2) - R(2, 0)) / 2., (R(1, 0) - R(0, 1)) / 2.}; // sin(theta) k
    const double s = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    idx_t i = 0;
    for (idx_t j = 1; j < 3; j++)
      if (R(j, j) > R(i, i))
        i = j;
    const double kNorm = sqrt((R(i, i) - c) * (1. - c));
    double k[3];
    for (idx_t j = 0; j < 3; j++)
      k[j] = ((R(j, i) + R(i, j)) / 2. - (j == i ? c : 0.)) / kNorm;
    // the sign of the axis from sin(theta) k (undetermined only at theta = pi exactly)
    const double sign = (k[0] * a[0] + k[1] * a[1] + k[2] * a[2]) < 0. ? -1. : 1.;
    theta = atan2(s, c);
    for (idx_t j = 0; j < 3; j++)
      rv[j] = sign * theta * k[j];
    return;
  }

  theta = acos(cosTheta);

  // axial vector of R - R^T
  rv[0] = (R(2, 1) - R(1, 2)) - (R(1, 2) - R(2, 1));
  rv[1] = (R(0, 2) - R(2, 0)) - (R(2, 0) - R(0, 2));
  rv[2] = (R(1, 0) - R(0, 1)) - (R(0, 1) - R(1, 0));
  rv /= 2.;

  if (jem::isTiny(theta))
    rv *= 1 / 2.; // infinitesimal rotation
  else
    rv *= theta / (2. * sin(theta));
}

void vec2mat(const Matrix &mat, const Vector &vec)
{
  const idx_t rows = mat.size(0);
  const idx_t cols = mat.size(1);
  JEM_ASSERT2(rows * cols == vec.size(),
              "Vector and Matrix not of the same size!");

  for (idx_t irow = 0; irow < rows; irow++)
  {
    mat(irow, ALL) = vec[SliceFromTo(irow * cols, (irow + 1) * cols)];
  }
}

void mat2vec(const Vector &vec, const Matrix &mat)
{
  const idx_t rows = mat.size(0);
  const idx_t cols = mat.size(1);
  JEM_ASSERT2(rows * cols == vec.size(),
              "Vector and Matrix not of the same size!");

  for (idx_t irow = 0; irow < rows; irow++)
  {
    vec[SliceFromTo(irow * cols, (irow + 1) * cols)] = mat(irow, ALL);
  }
}

void mul3(const Matrix &C, const Matrix &A, const Matrix &B)
{
  Mat3 T;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      T(i, j) = A(i, 0) * B(0, j) + A(i, 1) * B(1, j) + A(i, 2) * B(2, j);
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      C(i, j) = T(i, j);
}

void mul3(const Vector &y, const Matrix &A, const Vector &x)
{
  const Vec3 t = {x[0], x[1], x[2]};
  for (int i = 0; i < 3; i++)
  {
    double s = 0.;
    for (int j = 0; j < 3; j++)
      s += A(i, j) * t[j];
    y[i] = s;
  }
}

void expVec(const Matrix &Exp, const Vector &psi)
{
  const double theta = norm2(psi);
  const Vec3 p = {psi[0], psi[1], psi[2]};

  if (jem::isTiny(theta))
  {
    Mat3 S;
    skew3(S, p);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
        Exp(i, j) = (i == j ? 1. : 0.) + S(i, j); // infinitesimal rotation
  }
  else
  {
    const Vec3 k = {p[0] / theta, p[1] / theta, p[2] / theta};
    Mat3 K, KK;
    skew3(K, k);
    jem::numeric::matmul(KK, K, K);

    const double s = sin(theta);
    const double c = 1 - cos(theta);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
      {
        double e = (i == j ? 1. : 0.);
        e += s * K(i, j);
        e += c * KK(i, j);
        Exp(i, j) = e;
      }
  }
}

void expVecP(const Matrix &ExpP, const Vector &psi, const Vector &psiP)
{
  const double theta = norm2(psi);
  const Vec3 p = {psi[0], psi[1], psi[2]};
  const Vec3 pP = {psiP[0], psiP[1], psiP[2]};

  if (theta < TINY)
  {
    Mat3 S;
    skew3(S, pP);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
        ExpP(i, j) = S(i, j);
    return;
  }

  // derivative of norm
  const double thetaP = dot(psi, psiP) / theta;

  Vec3 k, kP;
  for (int i = 0; i < 3; i++)
  {
    k[i] = p[i] / theta;
    // Quotient rule
    kP[i] = (pP[i] * theta - p[i] * thetaP) / theta / theta;
  }

  Mat3 K, KP, KK, KKP, KPK;
  skew3(K, k);
  skew3(KP, kP);
  jem::numeric::matmul(KK, K, K);
  jem::numeric::matmul(KKP, K, KP);
  jem::numeric::matmul(KPK, KP, K);

  const double s = sin(theta);
  const double c = 1 - cos(theta);
  const double cosThetaP = cos(theta) * thetaP;
  const double sinThetaP = s * thetaP;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
    {
      double e = 0.;
      e += cosThetaP * K(i, j);
      e += s * KP(i, j);
      e += sinThetaP * KK(i, j);
      e += c * KKP(i, j);
      e += c * KPK(i, j);
      ExpP(i, j) = e;
    }
}

void expTangent(const Matrix &T, const Vector &v)
{
  const double t = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  const Vec3 p = {v[0], v[1], v[2]};
  double c[4];
  tangentCoeffs(c, t);
  Mat3 S;
  skew3(S, p);
  // [v x]^2 = v v^T - t I
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      T(i, j) = kron(i, j) + c[0] * S(i, j) + c[2] * (v[i] * v[j] - t * kron(i, j));
}

void expTangentInv(const Matrix &Tinv, const Vector &v)
{
  const double t = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  double c;
  if (t < 0.25) // c = (1 - x/2 cot(x/2))/x^2 = -sum_n (-1)^n B_2n t^(n-1)/(2n)!, B_2n the Bernoulli numbers
    c = 1. / 12. + t * (1. / 720. + t * (1. / 30240. + t * (1. / 1209600. + t * (1. / 47900160. + t * 691. / 1307674368000.))));
  else
  {
    const double x = sqrt(t);
    c = 1. / t - (1. + cos(x)) / (2. * x * sin(x));
  }
  const Vec3 p = {v[0], v[1], v[2]};
  Mat3 S;
  skew3(S, p);
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      Tinv(i, j) = kron(i, j) - 0.5 * S(i, j) + c * (v[i] * v[j] - t * kron(i, j));
}

void expTangentD(const Matrix &dT, const Vector &v, const Vector &w)
{
  const double t = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  const double vw = v[0] * w[0] + v[1] * w[1] + v[2] * w[2];
  double c[4];
  tangentCoeffs(c, t);
  const Vec3 p = {v[0], v[1], v[2]};
  const Vec3 q = {w[0], w[1], w[2]};
  Mat3 S, Sw;
  skew3(S, p);
  skew3(Sw, q);
  // [w x][v x] + [v x][w x] = v w^T + w v^T - 2 (v.w) I
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++)
      dT(i, j) = 2. * c[1] * vw * S(i, j) + c[0] * Sw(i, j) + 2. * c[3] * vw * (v[i] * v[j] - t * kron(i, j)) + c[2] * (v[i] * w[j] + w[i] * v[j] - 2. * vw * kron(i, j));
}

double trace(const Matrix &mat)
{
  const idx_t rank = mat.size(0);
  double ret = 0.;

  for (idx_t i = 0; i < rank; i++)
  {
    ret += mat(i, i);
  }
  return ret;
}

idx_t factorial(const idx_t n)
{
  JEM_PRECHECK2(n >= 0,
                "Cannot calculate the factorial of a negative number");

  if (n == 0)
    return 1;
  else
    return n * factorial(n - 1);
}

idx_t binom(const idx_t n, const idx_t k)
{
  JEM_PRECHECK2(
      n >= k,
      "Cannot compute the binomial coefficient for n smaller than k");

  return factorial(n) / factorial(k) / factorial(n - k);
}

double matrixNorm2(const Matrix &mat)
{
  double sum = 0;

  for (idx_t i = 0; i < mat.size(0); i++)
    for (idx_t j = 0; j < mat.size(1); j++)
      sum += mat(i, j) * mat(i, j);

  return sqrt(sum);
}

Matrix skew(const Vector &vec)
{
  Matrix res(3, 3);
  skew(res, vec);

  return res;
};

void skew(const Matrix &S, const Vector &vec)
{
  S = 0.;

  S(0, 1) = -1 * vec[2];
  S(0, 2) = 1 * vec[1];
  S(1, 2) = -1 * vec[0];
  S(1, 0) = 1 * vec[2];
  S(2, 0) = -1 * vec[1];
  S(2, 1) = 1 * vec[0];
}

Vector unskew(const Matrix &mat)
{
#ifndef NDEBUG
  if (fabs(mat(0, 0) + mat(1, 1) + mat(2, 2)) > TINY * matrixNorm2(mat) && fabs(mat(0, 0) + mat(1, 1) + mat(2, 2)) > TINY)
    TEST_NO_CONTEXT(mat)
#endif
  JEM_ASSERT2(fabs(mat(2, 1) + mat(1, 2) + mat(0, 2) + mat(2, 0) +
                   mat(1, 0) + mat(0, 1)) <= TINY * matrixNorm2(mat) ||
                  fabs(mat(2, 1) + mat(1, 2) + mat(0, 2) + mat(2, 0) +
                       mat(1, 0) + mat(0, 1)) <= TINY,
              "Matrix not skew-symmetric");
  JEM_ASSERT2(fabs(mat(0, 0) + mat(1, 1) + mat(2, 2)) <= TINY * matrixNorm2(mat) || fabs(mat(0, 0) + mat(1, 1) + mat(2, 2)) <= TINY,
              "Matrix trace not zero");

  Vector res(3);
  res = 0.;

  res[0] = mat(2, 1) - mat(1, 2);
  res[1] = mat(0, 2) - mat(2, 0);
  res[2] = mat(1, 0) - mat(0, 1);

  res /= 2.;

  return res;
}

void setDofValue(jive::util::Constraints &cons, const idx_t idof, const double rval)
{
  if (cons.isSlaveDof(idof) && cons.masterDofCount(idof) == 0 && cons.hasRvalue(idof))
    cons.setRvalue(idof, rval);
  else
    cons.addConstraint(idof, rval);
}

void linkDofs(jive::util::Constraints &cons, const idx_t idof, const idx_t jdof, const double coeff)
{
  // a prescribed master: JIVE would store idof = coeff * value of jdof
  if (cons.isSlaveDof(jdof) && cons.masterDofCount(jdof) == 0 && cons.hasRvalue(jdof))
  {
    setDofValue(cons, idof, coeff * cons.getRvalue(jdof));
    return;
  }

  if (cons.isSlaveDof(idof) && cons.masterDofCount(idof) == 1 && !cons.hasRvalue(idof))
  {
    double rval;
    IdxVector jdofs(1);
    Vector coeffs(1);
    cons.getConstraint(rval, jdofs, coeffs, idof);

    if (jdofs[0] == jdof && jem::numeric::abs(coeffs[0] - coeff) <= 0.)
      return;
  }

  cons.addConstraint(idof, jdof, coeff);
}

double getPenalty(const jem::util::Properties &props, const String &name, const double radius, const bool rigid,
                  const jem::util::Properties &globdat)
{
  jem::Ref<jem::Object> value;
  String word;
  props.get(value, name);
  if (!(jem::ObjectTraits<String>::toValue(word, value) && word == "auto"))
  {
    double penalty;
    props.get(penalty, name);
    return penalty;
  }

  double modulus = NAN;
  globdat.find(modulus, SolverNames::CONTACT_MODULUS);
  if (std::isnan(modulus))
    throw jem::IllegalInputException(props.getName(), "penalty = \"auto\" needs a lattice listed before, with young and "
                                                      "poisson_ratio (or shear_modulus) of its material");
  if (radius <= 0.)
    throw jem::IllegalInputException(props.getName(), "penalty = \"auto\" needs a contact radius");

  const double eStar = rigid ? modulus : modulus / 2.;
  return 0.75 * eStar * radius;
}

double getDampedFactor(const double xi)
{
  return sqrt(1. + xi * xi) + xi;
}

double getStepEnergy(const double oldPower, const double newPower, const jem::util::Properties &globdat)
{
  double t_new = 0.;
  double t_old = 0.;
  globdat.find(t_new, jive::util::Globdat::TIME);
  globdat.find(t_old, jive::util::Globdat::OLD_TIME);

  return 0.5 * (t_new - t_old) * (oldPower + newPower);
}
} // namespace jive_helpers
