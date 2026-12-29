#pragma once
struct OpdsStub {
  bool hasServers() const { return false; }
};
inline OpdsStub OPDS_STORE;
