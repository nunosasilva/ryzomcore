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

#include "stdweb.h"
#include <nel/web/json_fetcher.h>

#include <nel/misc/common.h>
#include <nel/misc/debug.h>
#include <nel/web/curl_certificates.h>

#include <curl/curl.h>

using namespace std;
using namespace NLMISC;

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NLWEB {

static const char *const HttpsScheme = "https://";
static const uint MaxUrlLength = 2048;

// ***************************************************************************
struct CJsonFetcher::CRequest
{
	CRequest() : Id(0), Curl(NULL), Headers(NULL), MaxSize(0), Refused(Ok), Checked(false) { }

	uint32 Id;
	std::string Url;
	CURL *Curl;
	curl_slist *Headers;
	std::string Text;
	uint32 MaxSize;
	/// Why the transfer was ended by writeCallback(), Ok when it was not
	TResult Refused;
	/// Were status and type of the answer checked, at its first bytes?
	bool Checked;
	char Error[CURL_ERROR_SIZE];
};

// ***************************************************************************
CJsonFetcher::CJsonFetcher(THostCheck hostCheck)
    : m_HostCheck(hostCheck)
    , m_MaxSize(8 * 1024 * 1024)
    , m_ConnectSeconds(10)
    , m_RequestSeconds(30)
    , m_MaxRunning(4)
    , m_MaxWaiting(32)
    , m_LastId(0)
    , m_Multi(NULL)
{
}

// ***************************************************************************
CJsonFetcher::~CJsonFetcher()
{
	cancelAll();
	if (m_Multi)
	{
		curl_multi_cleanup((CURLM *)m_Multi);
		curl_global_cleanup();
	}
}

// ***************************************************************************
void CJsonFetcher::setLimits(uint32 maxSize, uint connectSeconds, uint requestSeconds)
{
	m_MaxSize = maxSize;
	m_ConnectSeconds = connectSeconds;
	m_RequestSeconds = requestSeconds;
}

// ***************************************************************************
void CJsonFetcher::setMaxRequests(uint running, uint waiting)
{
	m_MaxRunning = std::max(running, 1u);
	m_MaxWaiting = waiting;
}

// ***************************************************************************
bool CJsonFetcher::checkUrl(const std::string &url, std::string &host, std::string &normalized, std::string &error)
{
	host.clear();
	normalized.clear();

	if (url.size() > MaxUrlLength)
	{
		error = toString("the address is longer than %u characters", MaxUrlLength);
		return false;
	}

	const size_t schemeSize = strlen(HttpsScheme);
	if (toLowerAscii(url.substr(0, schemeSize)) != HttpsScheme)
	{
		error = "the address must start with https://";
		return false;
	}

	// What curl, a proxy or a server could read in another way than this check is refused, not repaired
	for (size_t i = 0; i < url.size(); ++i)
	{
		const unsigned char c = (unsigned char)url[i];
		if (c <= 0x20 || c >= 0x7F || strchr("\\\"<>^`{|}#", c) != NULL)
		{
			error = "the address has a character that is not allowed (a space, a backslash, a '#', one of \"<>^`{|} or one "
			        "that is not ASCII): encode it with encodeURLParam()";
			return false;
		}
	}

	const size_t hostEnd = std::min(url.find_first_of("/?", schemeSize), url.size());
	const std::string name = toLowerAscii(url.substr(schemeSize, hostEnd - schemeSize));
	if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos
	    || name[0] == '.' || name[0] == '-' || name[name.size() - 1] == '.' || name[name.size() - 1] == '-'
	    || name.find("..") != std::string::npos)
	{
		error = "the address needs the name of a host after https://, without port, login or IP v6 address";
		return false;
	}

	host = name;
	normalized = HttpsScheme + name + (hostEnd == url.size() || url[hostEnd] == '?' ? "/" : "") + url.substr(hostEnd);
	return true;
}

// ***************************************************************************
bool CJsonFetcher::isJsonContentType(const std::string &contentType)
{
	// "application/json", then nothing or its parameters: "application/json; charset=utf-8"
	static const char *const json = "application/json";
	const size_t size = strlen(json);
	if (toLowerAscii(contentType.substr(0, size)) != json)
		return false;
	const size_t next = contentType.find_first_not_of(" \t", size);
	return next == std::string::npos || contentType[next] == ';';
}

// ***************************************************************************
uint32 CJsonFetcher::get(const std::string &url, std::string &error)
{
	std::string host, normalized;
	if (!checkUrl(url, host, normalized, error))
		return 0;
	if (!m_HostCheck || !m_HostCheck(host))
	{
		error = toString("the host '%s' is not allowed", host.c_str());
		return 0;
	}
	if (m_Waiting.size() >= m_MaxWaiting)
	{
		error = toString("too many requests: %u are waiting already", (uint)m_Waiting.size());
		return 0;
	}

	CRequest *request = new CRequest();
	if (++m_LastId == 0)
		++m_LastId;
	request->Id = m_LastId;
	request->Url = normalized;
	request->MaxSize = m_MaxSize;
	m_Waiting.push_back(request);
	return request->Id;
}

// ***************************************************************************
size_t CJsonFetcher::writeCallback(char *buffer, size_t size, size_t count, void *userData)
{
	CRequest *request = static_cast<CRequest *>(userData);
	const size_t length = size * count;

	// At the first bytes the headers are known: an answer that is no JSON is not loaded at all
	if (!request->Checked)
	{
		request->Checked = true;
		long status = 0;
		char *type = NULL;
		curl_easy_getinfo(request->Curl, CURLINFO_RESPONSE_CODE, &status);
		curl_easy_getinfo(request->Curl, CURLINFO_CONTENT_TYPE, &type);
		if (status != 200)
			request->Refused = Status;
		else if (!type || !isJsonContentType(type))
			request->Refused = NotJson;
	}
	if (request->Refused == Ok && (uint64)request->Text.size() + length > request->MaxSize)
		request->Refused = TooLarge;

	// a short count ends the transfer
	if (request->Refused != Ok)
		return length == 0 ? 1 : 0;

	request->Text.append(buffer, length);
	return length;
}

// ***************************************************************************
bool CJsonFetcher::start(CRequest *request)
{
	if (!m_Multi)
	{
		curl_global_init(CURL_GLOBAL_ALL);
		m_Multi = curl_multi_init();
		if (!m_Multi)
		{
			curl_global_cleanup();
			return false;
		}
	}

	CURL *curl = curl_easy_init();
	if (!curl)
		return false;

	request->Curl = curl;
	request->Error[0] = '\0';
	request->Headers = curl_slist_append(NULL, "Accept: application/json");

	curl_easy_setopt(curl, CURLOPT_URL, request->Url.c_str());
	curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, request->Headers);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 1L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, request->Error);
	curl_easy_setopt(curl, CURLOPT_PRIVATE, (char *)request);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, request);
	if (!m_UserAgent.empty())
		curl_easy_setopt(curl, CURLOPT_USERAGENT, m_UserAgent.c_str());

	// https only, to the host that was checked: a redirection could lead to any other one
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
	CCurlCertificates::useCertificates(curl);

	// no session: no cookie is read, kept or sent, and no login of a .netrc file
	curl_easy_setopt(curl, CURLOPT_NETRC, (long)CURL_NETRC_IGNORED);

	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, (long)m_ConnectSeconds);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, (long)m_RequestSeconds);
	// every encoding curl was built with; the limit of the size counts the decoded text
	curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

	if (curl_multi_add_handle((CURLM *)m_Multi, curl) != CURLM_OK)
	{
		release(request);
		return false;
	}
	return true;
}

// ***************************************************************************
void CJsonFetcher::release(CRequest *request)
{
	if (request->Curl)
	{
		if (m_Multi)
			curl_multi_remove_handle((CURLM *)m_Multi, request->Curl);
		curl_easy_cleanup(request->Curl);
		request->Curl = NULL;
	}
	if (request->Headers)
	{
		curl_slist_free_all(request->Headers);
		request->Headers = NULL;
	}
}

// ***************************************************************************
void CJsonFetcher::finish(CRequest *request, int curlResult, std::vector<CAnswer> &answers)
{
	CAnswer answer;
	answer.Id = request->Id;

	long status = 0;
	char *type = NULL;
	if (request->Curl)
	{
		curl_easy_getinfo(request->Curl, CURLINFO_RESPONSE_CODE, &status);
		curl_easy_getinfo(request->Curl, CURLINFO_CONTENT_TYPE, &type);
	}
	answer.Status = (uint32)status;

	if (request->Refused != Ok)
	{
		answer.Result = request->Refused;
	}
	else if (curlResult == CURLE_OPERATION_TIMEDOUT)
	{
		answer.Result = Timeout;
	}
	else if (curlResult != CURLE_OK)
	{
		answer.Result = Network;
	}
	else if (status != 200)
	{
		// (an answer without a body never reached writeCallback())
		answer.Result = Status;
	}
	else if (!type || !isJsonContentType(type))
	{
		answer.Result = NotJson;
	}
	else
	{
		answer.Result = Ok;
		answer.Text.swap(request->Text);
	}

	switch (answer.Result)
	{
	case Ok: break;
	case Status: answer.Detail = toString("the server answered with the status %u", answer.Status); break;
	case NotJson: answer.Detail = toString("the answer is '%s', not application/json", type ? type : ""); break;
	case TooLarge: answer.Detail = toString("the answer is larger than %u bytes", request->MaxSize); break;
	default: answer.Detail = request->Error[0] ? request->Error : curl_easy_strerror((CURLcode)curlResult); break;
	}
	if (answer.Result != Ok)
		nlwarning("WEB: no JSON from '%s': %s", request->Url.substr(0, request->Url.find('?')).c_str(), answer.Detail.c_str());

	answers.push_back(answer);
}

// ***************************************************************************
void CJsonFetcher::update(std::vector<CAnswer> &answers)
{
	while (m_Running.size() < m_MaxRunning && !m_Waiting.empty())
	{
		CRequest *request = m_Waiting.front();
		m_Waiting.pop_front();
		if (start(request))
		{
			m_Running.push_back(request);
		}
		else
		{
			strcpy(request->Error, "the transfer cannot be started");
			finish(request, CURLE_FAILED_INIT, answers);
			release(request);
			delete request;
		}
	}

	if (m_Running.empty())
		return;

	int running = 0;
	while (curl_multi_perform((CURLM *)m_Multi, &running) == CURLM_CALL_MULTI_PERFORM) { }

	int left = 0;
	while (CURLMsg *message = curl_multi_info_read((CURLM *)m_Multi, &left))
	{
		if (message->msg != CURLMSG_DONE)
			continue;

		char *data = NULL;
		curl_easy_getinfo(message->easy_handle, CURLINFO_PRIVATE, &data);
		CRequest *request = reinterpret_cast<CRequest *>(data);
		const int result = message->data.result;

		std::vector<CRequest *>::iterator it = std::find(m_Running.begin(), m_Running.end(), request);
		if (it == m_Running.end())
			continue;
		m_Running.erase(it);

		finish(request, result, answers);
		release(request);
		delete request;
	}
}

// ***************************************************************************
void CJsonFetcher::cancelAll()
{
	for (size_t i = 0; i < m_Running.size(); ++i)
	{
		release(m_Running[i]);
		delete m_Running[i];
	}
	m_Running.clear();
	for (size_t i = 0; i < m_Waiting.size(); ++i)
		delete m_Waiting[i];
	m_Waiting.clear();
}

} // namespace NLWEB

/* end of file */
