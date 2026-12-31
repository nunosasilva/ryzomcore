// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2026  Winch Gate Property Limited
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef NL_JSON_FETCHER_H
#define NL_JSON_FETCHER_H

#include <nel/misc/types_nl.h>

#include <deque>
#include <string>
#include <vector>

namespace NLWEB {

/**
 * Reads JSON texts from a few web servers, for scripts that must not get more than that: only a GET, only over https,
 * only from a host the application allows, without following a redirection, and only an answer that the server calls
 * JSON. The text is kept in memory and given back, nothing is written to a file and nothing is run.
 *
 * The transfers run while update() is called, in the thread that calls it. There are no threads.
 */
class CJsonFetcher
{
public:
	enum TResult
	{
		Ok,
		Network,  // no connection, no name, certificate refused...
		Timeout,
		Status,   // the server answered with another status than 200 (a redirection too)
		NotJson,  // the answer is not announced as application/json
		TooLarge
	};

	struct CAnswer
	{
		CAnswer() : Id(0), Result(Network), Status(0) { }

		uint32 Id;
		TResult Result;
		/// HTTP status, 0 when there was no answer
		uint32 Status;
		/// The JSON text when Result is Ok, else empty: the text of an error is not given
		std::string Text;
		/// For the log, not for a player
		std::string Detail;
	};

	/// Is the host allowed? It is given in lowercase.
	typedef bool (*THostCheck)(const std::string &host);

	/// \param hostCheck without one, every request is refused
	explicit CJsonFetcher(THostCheck hostCheck);
	~CJsonFetcher();

	void setUserAgent(const std::string &userAgent) { m_UserAgent = userAgent; }
	/// Largest answer in bytes (after decompression), and the times to connect and for a whole request in seconds
	void setLimits(uint32 maxSize, uint connectSeconds, uint requestSeconds);
	/// Transfers at the same time, and requests that wait for one of them to end
	void setMaxRequests(uint running, uint waiting);

	/** Checks the form of an address, not whether its host is allowed: "https://host/path?query", the host written
	 *	with letters, digits, dots and hyphens only. So there is no port, no login, no IP v6 address and no fragment,
	 *	and nothing that two readers of the address could understand in two ways (a backslash, a space, a control
	 *	character, a character that is not ASCII).
	 *	\param host the host in lowercase
	 *	\param normalized the address with scheme and host in lowercase, and "/" as path when it has none
	 */
	static bool checkUrl(const std::string &url, std::string &host, std::string &normalized, std::string &error);

	/// Is it "application/json", with or without parameters? Nothing else is: not text/html, not "application/problem+json"
	static bool isJsonContentType(const std::string &contentType);

	/** Asks for an address. It is checked with checkUrl() and the host check, whatever the caller checked before.
	 *	\return the number of the request, which its answer carries, or 0 with error set when it is refused
	 */
	uint32 get(const std::string &url, std::string &error);

	/// Goes on with the transfers and adds the answers of those that ended. To call often (each frame).
	void update(std::vector<CAnswer> &answers);

	/// Ends every request without an answer
	void cancelAll();

	/// Requests that have no answer yet
	uint getRequestCount() const { return (uint)(m_Running.size() + m_Waiting.size()); }

private:
	struct CRequest;

	CJsonFetcher(const CJsonFetcher &);
	CJsonFetcher &operator=(const CJsonFetcher &);

	bool start(CRequest *request);
	void finish(CRequest *request, int curlResult, std::vector<CAnswer> &answers);
	void release(CRequest *request);

	static size_t writeCallback(char *buffer, size_t size, size_t count, void *request);

	THostCheck m_HostCheck;
	std::string m_UserAgent;
	uint32 m_MaxSize;
	uint m_ConnectSeconds;
	uint m_RequestSeconds;
	uint m_MaxRunning;
	uint m_MaxWaiting;
	uint32 m_LastId;

	void *m_Multi; // CURLM
	std::vector<CRequest *> m_Running;
	std::deque<CRequest *> m_Waiting;
};

} // namespace NLWEB

#endif // NL_JSON_FETCHER_H

/* end of file */
