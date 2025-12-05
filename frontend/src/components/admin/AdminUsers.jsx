import { useState, useEffect } from 'react';
import AdminNav from './AdminNav';
import UserModal from './modals/UserModal';
import ConfirmModal from './modals/ConfirmModal';
import {
  PlusIcon,
  PencilIcon,
  TrashIcon,
  ShieldCheckIcon,
  KeyIcon,
  MagnifyingGlassIcon,
  ExclamationTriangleIcon
} from '@heroicons/react/24/outline';
import adminAPI from '../../services/adminAPI';

/**
 * 사용자 관리 컴포넌트
 * 사용자 목록, 추가, 삭제, 권한 관리
 */
const AdminUsers = () => {
  const [users, setUsers] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState(null);
  const [searchTerm, setSearchTerm] = useState('');
  const [showUserModal, setShowUserModal] = useState(false);
  const [showConfirmModal, setShowConfirmModal] = useState(false);
  const [selectedUser, setSelectedUser] = useState(null);
  const [confirmAction, setConfirmAction] = useState(null);
  const [successMessage, setSuccessMessage] = useState('');

  // sessionStorage에서 현재 사용자 정보 가져오기 (HttpOnly 쿠키 기반 인증)
  const currentUser = {
    user_id: parseInt(sessionStorage.getItem('userId') || '0'),
    username: sessionStorage.getItem('username') || ''
  };

  useEffect(() => {
    fetchUsers();
  }, []);

  useEffect(() => {
    if (successMessage) {
      const timer = setTimeout(() => setSuccessMessage(''), 3000);
      return () => clearTimeout(timer);
    }
  }, [successMessage]);

  const fetchUsers = async () => {
    try {
      setLoading(true);
      setError(null);
      const data = await adminAPI.getAllUsers();
      setUsers(data.users || []);
    } catch (err) {
      console.error('Failed to fetch users:', err);
      setError('사용자 목록을 불러오는데 실패했습니다.');
    } finally {
      setLoading(false);
    }
  };

  const handleAddUser = () => {
    setSelectedUser(null);
    setShowUserModal(true);
  };

  const handleSaveUser = async (userData) => {
    try {
      await adminAPI.addUser(userData);
      setSuccessMessage('사용자가 성공적으로 추가되었습니다.');
      setShowUserModal(false);
      fetchUsers();
    } catch (err) {
      console.error('Failed to add user:', err);
      alert(err.response?.data?.message || '사용자 추가에 실패했습니다.');
    }
  };

  const handleDeleteUser = (user) => {
    if (user.user_id === currentUser.user_id) {
      alert('자기 자신은 삭제할 수 없습니다.');
      return;
    }

    setSelectedUser(user);
    setConfirmAction({
      type: 'delete',
      title: '사용자 삭제',
      message: `정말 "${user.username}" 사용자를 삭제하시겠습니까?`,
      confirmText: '삭제',
      danger: true
    });
    setShowConfirmModal(true);
  };

  const handleToggleAdmin = (user) => {
    if (user.user_id === currentUser.user_id) {
      alert('자기 자신의 관리자 권한은 변경할 수 없습니다.');
      return;
    }

    const adminCount = users.filter(u => u.is_admin).length;
    if (user.is_admin && adminCount <= 1) {
      alert('최소 1명의 관리자가 필요합니다.');
      return;
    }

    setSelectedUser(user);
    setConfirmAction({
      type: 'toggleAdmin',
      title: '관리자 권한 변경',
      message: user.is_admin
        ? `"${user.username}"의 관리자 권한을 제거하시겠습니까?`
        : `"${user.username}"에게 관리자 권한을 부여하시겠습니까?`,
      confirmText: user.is_admin ? '권한 제거' : '권한 부여',
      danger: user.is_admin
    });
    setShowConfirmModal(true);
  };

  const handleResetPassword = (user) => {
    setSelectedUser(user);
    setConfirmAction({
      type: 'resetPassword',
      title: '비밀번호 재설정',
      message: `"${user.username}"의 비밀번호를 재설정하시겠습니까?`,
      confirmText: '재설정',
      danger: false,
      showPasswordField: true
    });
    setShowConfirmModal(true);
  };

  const handleConfirm = async (data) => {
    try {
      switch (confirmAction.type) {
        case 'delete':
          await adminAPI.deleteUser(selectedUser.user_id);
          setSuccessMessage('사용자가 삭제되었습니다.');
          break;

        case 'toggleAdmin':
          await adminAPI.updateUserAdminStatus(
            selectedUser.user_id,
            !selectedUser.is_admin
          );
          setSuccessMessage('관리자 권한이 변경되었습니다.');
          break;

        case 'resetPassword':
          if (!data?.password) {
            alert('새 비밀번호를 입력해주세요.');
            return;
          }
          await adminAPI.resetUserPassword(selectedUser.user_id, data.password);
          setSuccessMessage('비밀번호가 재설정되었습니다.');
          break;

        default:
          break;
      }

      setShowConfirmModal(false);
      fetchUsers();
    } catch (err) {
      console.error('Action failed:', err);
      alert(err.response?.data?.message || '작업에 실패했습니다.');
    }
  };

  const filteredUsers = users.filter(user =>
    user.username.toLowerCase().includes(searchTerm.toLowerCase()) ||
    (user.email && user.email.toLowerCase().includes(searchTerm.toLowerCase()))
  );

  return (
    <div className="min-h-screen bg-[#050505]">
      <AdminNav />

      <div className="pt-20 px-4 pb-8">
        <div className="max-w-7xl mx-auto">
          {/* 헤더 */}
          <div className="mb-12">
            <h1 className="font-daegu text-5xl md:text-7xl font-black text-white tracking-tighter mb-3 leading-none">
              사용자 관리
            </h1>
            <div className="h-1.5 w-32 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)] mb-4"></div>
            <p className="text-zinc-500 text-sm uppercase tracking-widest mb-2">
              User Management
            </p>
            <p className="text-zinc-400">시스템 사용자를 관리하고 권한을 설정합니다</p>
          </div>

          {/* 성공 메시지 */}
          {successMessage && (
            <div className="mb-6 bg-[#ccff00]/10 border-l-4 border-[#ccff00] px-6 py-4">
              <p className="text-[#ccff00] font-medium">{successMessage}</p>
            </div>
          )}

          {/* 상단 액션 바 */}
          <div className="mb-6 flex flex-col sm:flex-row gap-4 justify-between items-start sm:items-center">
            {/* 검색 바 */}
            <div className="relative w-full sm:w-96">
              <MagnifyingGlassIcon className="absolute left-4 top-1/2 transform -translate-y-1/2 w-5 h-5 text-zinc-500" />
              <input
                type="text"
                placeholder="사용자 이름 또는 이메일로 검색..."
                value={searchTerm}
                onChange={(e) => setSearchTerm(e.target.value)}
                className="w-full pl-12 pr-4 py-3 bg-zinc-900 border-2 border-zinc-800 text-white focus:border-[#ccff00] focus:outline-none transition-colors uppercase tracking-wider text-xs"
              />
            </div>

            {/* 추가 버튼 */}
            <button
              onClick={handleAddUser}
              className="flex items-center px-6 py-3 bg-[#ccff00] text-black hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] transition-all text-xs uppercase tracking-wider font-bold"
            >
              <PlusIcon className="w-4 h-4 mr-2" />
              사용자 추가
            </button>
          </div>

          {/* 사용자 테이블 */}
          {loading ? (
            <div className="bg-zinc-900 border-2 border-zinc-800 p-8">
              <div className="animate-pulse">
                <div className="h-10 bg-zinc-800 mb-4"></div>
                {[1, 2, 3].map(i => (
                  <div key={i} className="h-16 bg-zinc-800 mb-2"></div>
                ))}
              </div>
            </div>
          ) : error ? (
            <div className="bg-red-950/50 border-l-4 border-red-500 px-6 py-4">
              <p className="text-red-300">{error}</p>
            </div>
          ) : (
            <div className="bg-zinc-900 border-2 border-zinc-800 overflow-hidden">
              <div className="overflow-x-auto">
                <table className="w-full">
                  <thead className="bg-[#050505] border-b-2 border-zinc-800">
                    <tr>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        ID
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        사용자명
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        이메일
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        권한
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        가입일
                      </th>
                      <th className="px-6 py-4 text-right text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        작업
                      </th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-zinc-800">
                    {filteredUsers.map((user) => (
                      <tr
                        key={user.user_id}
                        className="hover:bg-zinc-800/50 transition-colors duration-200"
                      >
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          #{user.user_id}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap">
                          <div className="flex items-center gap-2">
                            <span className="text-sm font-bold text-white uppercase tracking-wide">
                              {user.username}
                            </span>
                            {user.user_id === currentUser.user_id && (
                              <span className="px-2 py-1 text-xs bg-[#ccff00] text-black font-bold uppercase tracking-wider">
                                본인
                              </span>
                            )}
                          </div>
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400">
                          {user.email || '-'}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap">
                          {user.is_admin ? (
                            <span className="px-3 py-1 inline-flex items-center text-xs font-bold uppercase tracking-wider bg-[#ccff00]/10 border border-[#ccff00] text-[#ccff00]">
                              <ShieldCheckIcon className="w-4 h-4 mr-1" />
                              관리자
                            </span>
                          ) : (
                            <span className="px-3 py-1 inline-flex text-xs font-bold uppercase tracking-wider border border-zinc-700 text-zinc-500">
                              일반
                            </span>
                          )}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          {new Date(user.created_at).toLocaleDateString('ko-KR')}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-right text-sm font-medium">
                          <div className="flex items-center justify-end space-x-2">
                            <button
                              onClick={() => handleToggleAdmin(user)}
                              className="p-2 border border-zinc-700 text-zinc-400 hover:text-[#ccff00] hover:border-[#ccff00] transition-all"
                              title={user.is_admin ? '관리자 권한 제거' : '관리자 권한 부여'}
                            >
                              <ShieldCheckIcon className="w-4 h-4" />
                            </button>
                            <button
                              onClick={() => handleResetPassword(user)}
                              className="p-2 border border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all"
                              title="비밀번호 재설정"
                            >
                              <KeyIcon className="w-4 h-4" />
                            </button>
                            <button
                              onClick={() => handleDeleteUser(user)}
                              className="p-2 border border-zinc-700 text-zinc-400 hover:text-red-400 hover:border-red-500 transition-all disabled:opacity-50 disabled:cursor-not-allowed"
                              title="삭제"
                              disabled={user.user_id === currentUser.user_id}
                            >
                              <TrashIcon className="w-4 h-4" />
                            </button>
                          </div>
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>

                {filteredUsers.length === 0 && (
                  <div className="text-center py-12">
                    <p className="text-zinc-500 uppercase tracking-wider text-sm">사용자가 없습니다.</p>
                  </div>
                )}
              </div>
            </div>
          )}

          {/* 통계 */}
          <div className="mt-6 flex items-center justify-between text-sm">
            <div className="text-zinc-500 font-mono">
              전체 <span className="text-white font-bold">{users.length}</span>명
              <span className="text-zinc-700 mx-2">|</span>
              관리자 <span className="text-[#ccff00] font-bold">{users.filter(u => u.is_admin).length}</span>명
            </div>
            {users.filter(u => u.is_admin).length <= 1 && (
              <div className="flex items-center text-yellow-400 border border-yellow-600/30 bg-yellow-950/20 px-3 py-2">
                <ExclamationTriangleIcon className="w-4 h-4 mr-2" />
                <span className="text-xs uppercase tracking-wider font-bold">최소 1명의 관리자가 필요합니다</span>
              </div>
            )}
          </div>
        </div>
      </div>

      {/* 모달들 */}
      {showUserModal && (
        <UserModal
          user={selectedUser}
          onClose={() => setShowUserModal(false)}
          onSave={handleSaveUser}
        />
      )}

      {showConfirmModal && (
        <ConfirmModal
          title={confirmAction.title}
          message={confirmAction.message}
          confirmText={confirmAction.confirmText}
          danger={confirmAction.danger}
          showPasswordField={confirmAction.showPasswordField}
          onConfirm={handleConfirm}
          onCancel={() => setShowConfirmModal(false)}
        />
      )}
    </div>
  );
};

export default AdminUsers;